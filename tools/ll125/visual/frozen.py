# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline Mansion transaction proof. No editor launches or writes into the run."""
import base64
import hashlib
import json
import re
import struct
import sys

import collect
import gallery_camera
import urp_evidence as urp
import visual
from collect import verify
from visual import require

try:
    from transaction import validate_run
except ModuleNotFoundError as error:
    if error.name != "transaction":
        raise
    validate_run = None

TICKS = (0, 66)
PHASES = "prepare ready capture sender receiver complete ack".split()
ORIGINALS = ("reference.png", "reference.exr", "receiver.png", "receiver.png.json",
             "receiver.linear.rgb", "receiver.linear.json", "receiver-state.json")


def digest(path):
    require(path.absolute() == path.resolve(strict=True) and path.is_file(), "redirected evidence")
    return verify.digest(path)


def receipts(root):
    files = {"reference.log": digest(root / "reference.log")}
    for tick in TICKS:
        for name in (*ORIGINALS, *(phase + ".json" for phase in PHASES)):
            key = f"{tick}/{name}"
            files[key] = digest(root / key)
    return files


def reference(records, sender, files, cam):
    require(all(r["run"] == sender["capture_id"] for r in records), "wrong source nonce")
    data = urp.reference_records(records, sender["capture_id"], files, cam, centered=True)
    require(data["camera"]["id"] == sender["camera"] == "12", "wrong evaluated camera")
    require(data["animation_frame"] == sender["tick"]
            and round(data["play_time_s"] * 1_000_000) == sender["time_us"], "source clock")
    require(data["exposure_ev"] == 0, "source gain")
    return data


def check_hashes(shot, files):
    for phase, display, linear in (("sender", "reference.png", "reference.exr"),
                                   ("receiver", "receiver.png", "receiver.linear.rgb")):
        receipt = shot[phase]
        require(receipt["display_sha256"] == files[display]
                and receipt["linear_sha256"] == files[linear], phase + " original digest")


def signature(value):
    # GeometrySignature and the retained page use canonical Base64 SHA-256.
    require(isinstance(value, str) and len(value) == 44, "invalid Unity signature")
    raw = base64.b64decode(value, validate=True)
    require(len(raw) == 32 and base64.b64encode(raw).decode("ascii") == value, "invalid Unity digest")


def applied_state(folder, record, info):
    state = verify.read(folder / "receiver-state.json")
    for key in ("session", "capture_id", "sequence", "evaluated_tick", "shader_time_us"):
        urp.exact(state[key], record[key], "applied " + key)
    require(state["camera"] == info["camera"] and state["state"] == record["state_before"]
            and visual.label(state["scene"]),
            "unbound receiver state")
    signature(state["wall"])
    signature(state["retained"])
    # A slash can occur inside the digest itself.
    bake = re.fullmatch(r"([^/]+)/(.{44})/(0|[1-9][0-9]{0,9})", state["bake"])
    require(bake and visual.label(bake[1]) and int(bake[3]) < 2**32, "invalid retained bake")
    signature(bake[2])
    urp.exact(state["lights"], 1, "direct light count")
    urp.exact(state["materialKey"], 1, "applied material")
    require(re.fullmatch(verify.SHA, state["material"]) and re.fullmatch(verify.SHA, state["state"]),
            "applied state digest")
    urp.exact(state["westX"], -.5 if record["tick"] else -.25, "west wall position")
    require(all(type(state[k]) is int for k in ("wallPage", "retainedPage"))
            and 0 <= state["retainedPage"] < 65534
            and (state["wallPage"] in (-1, 65535) if record["tick"] else 0 <= state["wallPage"] < 65534),
            "stale or lost lightmap binding")
    return state


def decode(folder, files):
    return {"reference.Linear.rgb": collect.exr(folder / "reference.exr", reference_half=True),
            "destination.Linear.rgb": urp.rgb(folder / "receiver.linear.rgb", files["receiver.linear.rgb"]),
            "reference.Display.rgb": collect.png(folder / "reference.png"),
            "destination.Display.rgb": collect.png(folder / "receiver.png")}


def audit(root, gallery, *, save_tick=None, version=2):
    """Return JSON-ready control evidence. Optionally retain a shot's decoded bytes for collection."""
    require(type(version) is int and version in (1, 2), "unsupported control audit version")
    require(validate_run is not None, "1365 transaction validator unavailable")
    inputs, shots = collect.schedule(gallery, "mansion")
    require(tuple(shots) == TICKS, "Mansion schedule")
    defaults = verify.read(gallery / "mansion.json")["camera"]
    files = receipts(root)
    transactions = validate_run(root)
    # Both engines include tick-dependent state in their own frozen fingerprints.
    for role in ("sender", "receiver"):
        first, second = (shot[role]["state_before"] for shot in transactions)
        require(re.fullmatch(verify.SHA, first) and re.fullmatch(verify.SHA, second)
                and first != second, "invalid or stale " + role + " state")
    marker = "BLENDITY_REFERENCE_V1 "
    log = (root / "reference.log").read_text(encoding="utf8")
    records = [json.loads(line[len(marker):], object_pairs_hook=verify.unique)
               for line in log.splitlines() if line.startswith(marker)]
    require(len(records) == 4 and "Recovered an unsaved copy" not in log, "source log")
    frames, saved = [], None
    for i, tick in enumerate(TICKS):
        shot = transactions[i]
        sender = shot["sender"]
        require(sender["tick"] == tick and re.fullmatch(verify.SHA, sender["revision"]),
                "Mansion revision or tick")
        originals = {name: files[f"{tick}/{name}"] for name in ORIGINALS}
        check_hashes(shot, originals)
        cam = gallery_camera.camera(shots[tick]["Mono"], defaults)
        source = reference(records[2*i:2*i+2], sender, originals, cam)
        folder = root / str(tick)
        unity = receiver(folder, shot["receiver"], originals, cam)
        state = applied_state(folder, shot["receiver"], unity["linear"]["camera"])
        images = decode(folder, originals)
        check_transfer(images["destination.Linear.rgb"], images["destination.Display.rgb"])
        frames.append(dict(transaction=shot, source=source, unity=unity, camera=cam, applied=state,
                           decoded={k: hashlib.sha256(v).hexdigest() for k, v in images.items()}))
        if tick == save_tick:
            saved = images
        del images
    require(frames[0]["source"]["job"] < frames[1]["source"]["job"], "source job order")
    urp.exact(frames[0]["source"]["sampling"], frames[1]["source"]["sampling"], "sampling drift")
    require(frames[0]["applied"]["wall"] != frames[1]["applied"]["wall"], "unchanged wall")
    for key in ("scene", "retained", "retainedPage", "bake", "material", "materialKey"):
        urp.exact(frames[0]["applied"][key], frames[1]["applied"][key], "receiver drift " + key)
    for key in ("build", "hardware", "scene", "quality"):
        require(frames[0]["unity"]["linear"]["camera"][key] ==
                frames[1]["unity"]["linear"]["camera"][key], "Unity drift " + key)
    require(files == receipts(root) and transactions == validate_run(root), "run changed during decode")
    if version == 2:
        for frame in frames:
            frame["sampler"] = visual.sampler_evidence(frame["transaction"])
    report = dict(version=version, status="blocked", reason="control audit only", inputs=inputs,
                  files=files, frames=frames)
    return report if save_tick is None else (report, saved)

def encode(value):
    if value <= 0:
        return 0
    if value >= 1:
        return 255
    srgb = value * 12.92 if value <= .0031308 else 1.055 * value ** (1/2.4) - .055
    return int(255 * srgb + .5)


def calibration(controls):
    expected = [.001517635]*3 + [.18116424]*3 + [.05126946, .2158605, .5271151, 1.6479406, 1, 0]
    measured = controls["measured"]
    require(isinstance(measured, list) and len(measured) == len(expected)
            and all(visual.number(x) and abs(x-y) <= 1e-5 for x, y in zip(measured, expected)),
            "URP float patch calibration")
    require(visual.number(controls["gain"]) and controls["gain"] == 1
            and visual.number(controls["exposure_ev"]) and controls["exposure_ev"] == 0,
            "URP applied gain")
    urp.exact(controls, dict(gain=controls["gain"], exposure_ev=controls["exposure_ev"],
              view="Standard-sRGB", order="gain,clamp01,sRGB,round8", measured=measured,
              encoded=[encode(x) for x in measured], doubleGain=[encode(2*x) for x in measured]),
              "URP output transform")


def receiver(folder, record, files, cam):
    data = verify.read(folder / "receiver.linear.json")
    info = verify.read(folder / "receiver.png.json")
    urp.unity_info(info, f'Gallery_mansion_{record["tick"]}_Mono')
    require(info["image"] == "receiver.png" and info["output"] == "Derived Standard-sRGB"
            and (info["width"], info["height"]) == (1920, 1080)
            and visual.label(info["hardware"]) and visual.label(info["quality"]), "URP output")
    urp.unity_camera(info, cam)
    linear = data["linear"]
    urp.unity_pass(linear, info)
    urp.exact(linear["camera"], dict(info, image="receiver.linear.rgb", output="Scene Linear"),
              "URP linear camera")
    require(linear["passFormat"] == "R32G32B32A32_SFloat", "URP float format")
    calibration(data["controls"])
    urp.exact(data, dict(schema=2, capture_id=record["capture_id"], image="receiver.linear.rgb",
              sha256=files["receiver.linear.rgb"], displaySha256=files["receiver.png"],
              displayMetadataSha256=files["receiver.png.json"], targetFormat=linear["passFormat"],
              encoding="RGB32F_LE", origin="top-left", colorSpace="Linear Rec709",
              linear=linear, controls=data["controls"]), "URP frozen receipt")
    return data

def check_transfer(linear, display):
    require(len(linear) == len(display)*4 and all(
        encode(x) == code for (x,), code in zip(struct.iter_unpack("<f", linear), display)),
        "Unity display does not derive from linear")


def observations(folder, frame, revision, card_digest):
    transaction = frame["transaction"]
    proof = dict(probes=None, calibrated=True)
    inventory = {}
    for side, role in (("reference", "sender"), ("destination", "receiver")):
        data = verify.read(folder / (side + ".observed.json"))
        record = transaction[role]
        require(set(data) == {"version", "joined", "receipt", "materials", "overrides", "landmarks",
                              "probes", "card", "observer"} and visual.identifier(data["observer"]),
                "measurement schema")
        urp.exact([data[k] for k in ("version", "joined", "receipt", "card")],
                  [1, revision, record, card_digest], "unbound observations")
        ids = data["materials"]
        require(isinstance(ids, list) and ids and all(map(visual.identifier, ids))
                and len(ids) == len(set(ids)), "applied material IDs")
        require(data["overrides"] == [], "unresolved material overrides")
        inventory[side] = set(ids)
        require(str(frame["applied"]["materialKey"]) in inventory[side], "missing applied material")
        marks = data["landmarks"]
        require(isinstance(marks, dict) and marks and all(map(visual.identifier, marks))
                and all(map(visual.point, marks.values()))
                and len(set(map(tuple, marks.values()))) == len(marks), "observed landmarks")
        proof[side] = data
        require(isinstance(data["probes"], dict) and set(data["probes"]) == set(visual.GROUPS),
                "scene probes")
        if side == "reference":
            proof["probes"] = data["probes"]
        urp.exact(data["probes"], proof["probes"], "different probe locations")
    require(inventory["destination"] == {str(frame["applied"]["materialKey"])},
            "unexpected destination material")
    require(proof["reference"]["observer"].casefold() != proof["destination"]["observer"].casefold(),
            "independent observers required")
    return proof, inventory


def measure(target, images, frame, proof, inventory):
    coords, ranges = visual.probe_points(proof["probes"])
    target.mkdir(parents=True)
    samples = {}
    for name, raw in images.items():
        side, output, _ = name.split(".")
        path = target / name
        path.write_bytes(raw)
        samples[side, output] = visual.pixels(path, frame["decoded"][name], output == "Linear", coords)
    return visual.measure(proof, inventory, samples, ranges, False)


PILOT_FILES = ("pilot.json", "build.json", "Gallery_mansion_0_Mono.scene", "card/project.json",
               "card/image.png", "card/image.png.json", "card/image.linear.json", "card/image.linear.rgb")


def pilot_proof(root, gallery, report, revision, stamp, observed):
    # Import only for a joined replay. Older offline camera staging bundles omit the pilot.
    original = sys.path[:]
    try:
        sys.path.insert(0, str(collect.TOOLS))
        from ll125.visual.pilot import pilot
    except ModuleNotFoundError as error:
        raise ValueError("1371 pilot verifier unavailable") from error
    finally:
        sys.path[:] = original
    staged = root / "Gallery_mansion_0_Mono.scene"
    require(staged.read_bytes() == pilot.mansion(gallery) and stamp["staged"] == digest(staged),
            "wrong staged Mansion")
    ids = [f["transaction"]["sender"]["capture_id"] for f in report["frames"]]
    urp.exact(verify.read(root / "pilot.json"), dict(joined=revision, inputs=report["inputs"],
              scene=stamp["staged"], capture_ids=ids), "wrong pilot run")
    builds = verify.read(root / "build.json")
    require(builds["editor"] == stamp["binary"] and re.fullmatch(verify.SHA, builds["unity"]),
            "wrong pilot build")
    urp.exact(pilot.card(root / "card"), observed, "wrong calibration observations")
    info = verify.read(root / "card/image.png.json")
    camera = report["frames"][0]["unity"]["linear"]["camera"]
    require(all(info[key] == camera[key] for key in ("build", "hardware")), "different card renderer")


def ingest(folder, target, gallery, pair, revision, pose):
    tick = pose["tick"]
    require(type(tick) is int and tick in TICKS and folder.name == "Mono"
            and folder.parent.name == str(tick) and re.fullmatch("[0-9a-f]{40}", revision),
            "wrong frozen job")
    root = folder.parent.parent
    local = ("reference.json", "reference.observed.json", "destination.observed.json", "card.json")
    files = {name: digest(folder / name) for name in local}
    manifest = digest(folder / "observations.json")
    files.update({name: digest(root / name) for name in PILOT_FILES})
    report, images = audit(root, gallery, save_tick=tick)
    frame = report["frames"][TICKS.index(tick)]
    sampler = visual.sampler_evidence(frame["transaction"])
    urp.exact(frame["sampler"], sampler, "unbound sampler evidence")
    receipt = frame["transaction"]["sender"]
    files.update(report["files"])
    identity = dict(joined=revision, scene="mansion", eye="Mono", profile="UnityUrp",
                    inputs=report["inputs"], shot=pose)
    urp.exact(pair, dict(identity, frozen=1, files=files, locked=False, route="native",
                         stage="initial" if tick == 0 else "changed"), "frozen manifest")
    stamp = verify.read(folder / "reference.json")
    require(all(re.fullmatch(verify.SHA, stamp[k]) for k in ("binary", "staged"))
            and visual.identifier(stamp["hardware"]), "source provenance")
    urp.exact(stamp, dict(identity, run=receipt["capture_id"], receipt=receipt,
                          binary=stamp["binary"], staged=stamp["staged"], hardware=stamp["hardware"]),
              "source binding")
    pilot_proof(root, gallery, report, revision, stamp, verify.read(folder / "card.json"))
    proof, inventory = observations(folder, frame, revision, files["card.json"])
    require(all(files[name] == digest(folder / name) for name in local)
            and all(files[name] == digest(root / name) for name in PILOT_FILES)
            and manifest == digest(folder / "observations.json"), "observations changed")
    metrics, failures, missing = measure(target, images, frame, proof, inventory)
    # A supported sampling policy is not a native Look lock or a review verdict.
    result = dict(frozen=1, sampler=sampler, status="failed" if failures else "blocked",
                  reason="distinct samplers documented, native Look lock and review pending",
                  manifest=manifest, metrics=metrics, failures=failures, missing=missing,
                  transaction=frame["transaction"], decoded=frame["decoded"])
    (target / "diagnostic.json").write_text(json.dumps(result, allow_nan=False), encoding="utf8")
    return result
