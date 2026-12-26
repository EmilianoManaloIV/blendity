# SPDX-License-Identifier: GPL-2.0-or-later
"""Schedule gallery shots and collect native receiver files into visual.py pairs."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import struct
import sys
import zlib

import visual
from visual import require
from linear import exr

TOOLS = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(TOOLS))
from ll125.live import verify
import image_compare
import urp_evidence
import frozen

ERRORS = (ValueError, TypeError, KeyError, IndexError, OSError, OverflowError,
          AttributeError, RecursionError, struct.error, zlib.error, ZeroDivisionError)


def schedule(gallery, scene):
    path = gallery / (scene + ".json")
    plan = verify.read(path)
    inputs = dict(json=verify.digest(path), scene=verify.digest(gallery / (scene + ".scene")))
    require(plan["id"] == scene and plan["sha256"] == inputs["scene"]
            and plan["hz"] == 60 and plan["version"] == 1
            and plan["camera"]["resolution"] == [1920, 1080], "gallery identity")
    ticks = {}
    for pose in plan["captures"]:
        tick = pose["tick"]
        eye = pose.get("eye", "mono").capitalize()
        require(type(tick) is int and tick >= 0 and eye not in ticks.setdefault(tick, {}),
                "invalid or repeated shot")
        ticks[tick][eye] = pose
    expected = {"Left", "Right"} if scene == "vr" else {"Mono"}
    require(ticks and all(set(shots) == expected for shots in ticks.values()), "missing eyes")
    return inputs, ticks


def png(path):
    # Guard the shared renderer reader against wrong dimensions, damaged chunks
    # and unsupported files. Native RGBA exports require an opaque background.
    raw = path.read_bytes()
    require(len(raw) > 8 and raw[:8] == b"\x89PNG\r\n\x1a\n", "PNG signature")
    at, compressed = 8, bytearray()
    while at < len(raw):
        size, tag = struct.unpack_from(">I4s", raw, at)
        body = raw[at+8:at+8+size]
        crc, = struct.unpack_from(">I", raw, at+8+size)
        require(zlib.crc32(tag + body) == crc, "PNG CRC")
        if at == 8:
            require(tag == b"IHDR", "PNG header")
            w, h, bits, kind, comp, filt, interlace = struct.unpack(">IIBBBBB", body)
            require((w, h, bits, comp, filt, interlace) == (1920, 1080, 8, 0, 0, 0)
                    and kind in (2, 6), "expected 1080p RGB(A)8")
        else:
            require(tag not in (b"IHDR", b"tRNS", b"acTL"), "unexpected PNG chunk")
        at += 12 + size
        if tag == b"IDAT":
            compressed.extend(body)
        if tag == b"IEND":
            break
    require(at == len(raw) and tag == b"IEND" and size == 0, "PNG end")
    stride = 1920 * (4 if kind == 6 else 3) + 1
    decoder = zlib.decompressobj()
    rows = decoder.decompress(compressed, stride * 1080 + 1)
    require(decoder.eof and not decoder.unused_data and len(rows) == stride*1080
            and max(rows[::stride]) <= 4, "invalid PNG rows")
    if kind == 6:
        # Constant 255 alpha has a known residual for every PNG predictor.
        for y in range(1080):
            offset = y*stride
            f = rows[offset]
            alpha = rows[offset+4:offset+stride:4]
            above = 255 if y else 0
            first = (255, 255, 255-above, 255-above//2, 255-above)[f]
            rest = (255, 0, 255-above, 255-(255+above)//2, 0)[f]
            require(alpha[0] == first and alpha[1:] == bytes([rest])*1919, "nonopaque frame")
    return image_compare.read_png(str(path))[2]


def native_dir(folder, profile):
    return folder / "native" if profile.startswith(("Blender", "Godot")) else folder


def check_reference(folder, pair):
    stamp = verify.read(folder / "reference.json")
    require(stamp["shot"] == pair["shot"] and stamp["joined"] == pair["joined"]
            and stamp["inputs"] == pair["inputs"] and stamp["profile"] == pair["profile"]
            and stamp["scene"] == pair["scene"] and stamp["eye"] == pair["eye"],
            "wrong reference job")
    log = (folder / "reference.log").read_text(encoding="utf8", errors="replace")
    opened = re.search(r"^Opened " + re.escape(stamp["filename"]) + r" \([1-9]\d* objects\)$", log, re.M)
    require(opened and "Recovered an unsaved copy" not in log, "scene open failed")
    camera = pair.get("reference_camera") or pair["reference"]["Display"]["camera"]
    require(camera != "none" and re.search(r"^Active Camera: " + re.escape(camera)
            + r"(?: \(by name; none chosen\))?$", log[opened.end():], re.M),
            "unverified reference camera")


def receipts(folder, profile, paired=False):
    names = ["reference.png", "reference.log", "reference.json"]
    if profile.startswith("Blender"):
        names += ["reference.exr", "native/destination.json", "native/destination.Linear.rgb",
                  "native/destination.Display.rgb"]
    elif profile.startswith("Godot"):
        names += ["native/image.png", "native/manifest.json"]
    else:
        names += ["image.png", "image.txt" if profile.startswith("Unreal") else "image.png.json"]
    if profile == "UnityUrp" and (paired or any((folder / n).exists() for n in urp_evidence.EXTRA)):
        names.extend(urp_evidence.EXTRA)
    return {n: verify.digest(folder / n) for n in names}


def native(folder, profile, eye, pair):
    """Read the sidecar produced by each bridge, retaining native observations."""
    dest = pair["destination"]
    if profile.startswith("Blender"):
        data = verify.read(folder / "destination.json")
        for output in ("Display", "Linear"):
            dest[output] = data[output]
        return
    require(eye == "Mono", "mono-only receiver capture")
    path = folder / "image.png"
    m = dest["Display"]
    if profile.startswith("Unity"):
        info = verify.read(folder / "image.png.json")
        for key in ("hardware", "quality", "camera", "build"):
            if not visual.identifier(info[key]):
                require(visual.label(info[key]), "empty Unity ID")
                info[key] = hashlib.sha256(info[key].encode("utf8")).hexdigest()
        for key in ("profile", "width", "height", "camera", "build", "hardware", "quality"):
            require(info[key] == m[key], "Unity " + key)
        require(info["scene"] == pair["native_scene"] and info["output"] == "Display PNG"
                and info["image"] == path.name and info["near"] == m["near_m"]
                and info["far"] == m["far_m"]
                and info["orthographic"] == (m["projection"] == "Orthographic"),
                "Unity camera mismatch")
        ratio = 1920/1080
        require(math.isclose(info["aspect"], ratio, rel_tol=1e-5), "Unity aspect")
        if info["orthographic"]:
            require(math.isclose(info["orthoSize"] * 2 * ratio, m["lens"], rel_tol=1e-5),
                    "Unity orthographic span")
        else:
            fov = math.degrees(2 * math.atan(m["sensor_mm"] / (2 * ratio * m["lens"])))
            require(math.isclose(info["verticalFov"], fov, rel_tol=1e-5), "Unity FOV")
    elif profile.startswith("Unreal"):
        report = (folder / "image.txt").read_text(encoding="utf-8")
        fields = dict(line.split("=", 1) for line in report.splitlines() if "=" in line)
        request = fields["request"].split()
        require(report.startswith("preview v1\n") and len(request) == 13 and
                request[:7] == [profile, "1920", "1080", "0", "0", "1920", "1080"]
                and list(map(float, request[7:10])) == [m["lens"], m["sensor_mm"], m["exposure_ev"]]
                and fields["camera"] == pair["native_camera"] and pair["route"] == "preview"
                and fields["manual"].split()[0] == "1"
                and math.isclose(float(fields["near_cm"])/100, m["near_m"], rel_tol=1e-5)
                and fields["png_sha1"].lower() == hashlib.sha1(path.read_bytes()).hexdigest(),
                "Unreal preview mismatch")
        require(fields["pose"].strip() and re.search(r"^engine=\S.*? gpu=\S.*? frame=\d+\b", report, re.M)
                and math.isclose(float(fields["manual"].split()[1].removeprefix("bias_ev=")),
                                 m["exposure_ev"], rel_tol=1e-5), "Unreal applied settings")
        controls = pair["unreal"]
        require(list(map(float, request[10:])) == [controls[k] for k in ("fog", "bloom", "vignette")]
                and f"fog_flag={int(controls['fog'])}" in report.split(), "Unreal effects")
        path_trace = profile == "UnrealPath"
        require(("Skipped bloom and vignette translation." in report) == path_trace,
                "Unreal translation")
        post = dict(token.split("=", 1) for token in fields["manual"].split()[1:])
        for key in ("bloom", "vignette"):
            applied = float(post[key])
            require(math.isfinite(applied) and (path_trace or math.isclose(
                applied, controls[key], rel_tol=1e-5)), "Unreal " + key)
        pair["exceptions"].append(report)
    else:
        info = verify.read(folder / "manifest.json")
        require(info["image"] == verify.digest(path), "Godot image")
        for k in m.keys() - {"image"}:
            require(info[k] == m[k], "Godot " + k)
        require(info["profile"] == profile, "Godot profile")
        pair["exceptions"].append("Godot comparison requires independent verification")
    if profile == "UnityUrp" and "Linear" in dest:
        return urp_evidence.unity(folder, pair, verify)
    require("Linear" not in dest, "unexpected linear claim")


def check_blender_session(path, connection):
    # check_wire has already validated frame boundaries, counts and digests.
    # Check the recorded identities against the protocol bytes as relay.forward does.
    bound = synced = frames = 0
    with path.open("rb") as stream:
        while line := stream.readline((4 << 20) + 1):
            msg = json.loads(line, object_pairs_hook=verify.unique)
            stream.seek(msg.get("bin", 0), 1)
            frames += 1
            kind = msg["t"]
            if kind == "sync_end":
                synced = synced or frames
            if kind == "ll125":
                require(not bound and msg["ready"] is True and type(msg["v"]) is int
                        and msg["v"] == 1, "invalid Blender wire binding")
                bound = frames
            if kind == "ll125" or kind.startswith("ll125_"):
                require(bound and all(msg[k] == connection[k] for k in ("session", "peer", "scene")),
                        "wrong Blender wire identity")
    require(bound, "missing Blender wire binding")
    require(synced, "missing Blender wire sync")
    return max(bound, synced)


def check_blender(folder, wire, src, receiver, connections, profile):
    # normalize.export indexes the original scene.render.engine observations.
    log = verify.read(folder / "blender.log")
    run = wire.parent / "run" / src["scene"]
    ready = []
    for index, connection in enumerate(connections):
        connected = verify.number(connection["connected"], "connected")
        if index:
            require(src["ms"]["up"] <= connected <= log["reconnects"][0],
                    "Blender relay outside recovery window")
        path = wire / src["scene"] / f"blender-{index}.bin"
        ready.append(check_blender_session(path, connection))
    engines = {"BlenderEevee": "BLENDER_EEVEE", "BlenderCycles": "CYCLES"}
    require(log["profile"] == receiver["profile"] == engines[profile], "Blender engine mismatch")
    for event in receiver["events"]:
        stage = event["stage"]
        name = f"blender{verify.STAGES.index(stage) + 1}.json"
        path = run / name
        require(verify.digest(path) == log["files"][name], "Blender readback digest mismatch")
        row = verify.read(path)
        require(all(row[k] == receiver[k] == log[k] for k in
                    ("profile", "binding", "version", "bridgeVersion", "project")),
                "Blender readback metadata mismatch")
        require(all(type(row[k]) is type(event[k]) and row[k] == event[k]
                    for k in ("ms", "session", "seq", "local")),
                "Blender readback event mismatch")
        recovered = len(connections) == 2 and stage in ("rejoined", "deleted")
        index = int(recovered)
        require(row["peer"] == connections[index]["peer"], "Blender readback peer mismatch")
        # The Blender link counts each dispatched frame once per connection.
        messages = verify.number(row["native"]["messages"], "Blender messages")
        require(ready[index] <= messages == event["seq"] <= connections[index]["frames"],
                "Blender sequence outside bound wire")
        for key in ("disconnects", "reconnects"):
            require(row[key] == (log[key] if recovered else [])
                    and all(type(ms) is int for ms in row[key]), "Blender connection history mismatch")


def bind_live(root, gallery, scene, profile, revision, link, wire=None):
    app = next(a for a in verify.APPS if profile.lower().startswith(a))
    folder = root / scene
    src = verify.source(folder, gallery, scene, revision)
    require(app != "blender" or wire is not None, "Blender live evidence requires wire")
    receiver = verify.receiver(folder, src, app, relayed=wire is not None)
    peer = receiver["peer"]
    if wire is not None:
        verify.check_wire(wire / scene, src, receiver, verify.source_ids(src)[1])
        connections = verify.read(wire / scene / "end.json")["connections"][app]
        # The export header identifies the first peer, even after reconnection.
        if app == src["drop"] and link["stage"] in ("rejoined", "deleted"):
            peer = verify.label(connections[1], "peer", verify.TOKEN)
        if app == "blender":
            check_blender(folder, wire, src, receiver, connections, profile)
    if app != "blender":
        require(receiver["profile"] == profile, "live profile mismatch")
    verify.number(link["seq"], "live sequence")
    require(link["sender"] == src["sender"] and link["binding"] == src["binding"]
            and peer == link["peer"]
            and any(all(event[k] == link[k] for k in ("stage", "seq", "session"))
                    for event in receiver["events"]), "live capture mismatch")


def collect(folder, target, gallery, scene, profile, revision, inputs, pose, eye, live, wire=None):
    pair = verify.read(folder / "observations.json")
    require(pair["joined"] == revision and pair["inputs"] == inputs and pair["shot"] == pose
            and pair["stage"] in verify.STAGES and pair["profile"] == profile
            and pair["scene"] == scene and pair["eye"] == eye, "stale observation")
    if live or wire is not None or "live" in pair:
        require(live and pair["stage"] == pair["live"]["stage"], "live evidence required")
        bind_live(live, gallery, scene, profile, revision, pair["live"], wire)
    if "frozen" in pair:
        require((scene, profile, eye) == ("mansion", "UnityUrp", "Mono"), "frozen route")
        return frozen.ingest(folder, target, gallery, pair, revision, pose)
    paired = profile == "UnityUrp" and "Linear" in pair["destination"]
    require(pair["files"] == receipts(folder, profile, paired), "capture digest mismatch")
    check_reference(folder, pair)
    receiver = native_dir(folder, profile)
    record = native(receiver, profile, eye, pair)
    if paired:
        plan = verify.read(gallery / (scene + ".json"))
        return urp_evidence.ingest(folder, target, pair, plan, record, verify, png, exr)
    if profile == "UnityUrp":
        require("image.linear.json" not in pair["files"], "incomplete Unity evidence")
    target.mkdir(parents=True)
    for side in ("reference", "destination"):
        entry = pair[side]
        for output in ("Display", "Linear"):
            if output == "Linear" and not profile.startswith("Blender"):
                require(output not in entry, "display-only export")
                continue
            m = entry[output]
            require(m["time_us"] == round(pose["tick"] * 1000000 / 60), "wrong gallery clock")
            filename = f"{side}.{output}.rgb"
            if side == "destination" and profile.startswith("Blender"):
                raw = (receiver / filename).read_bytes()
                require(m["image"] == hashlib.sha256(raw).hexdigest(), "Blender digest")
            else:
                raw = (exr(folder / "reference.exr") if output == "Linear" else
                       png(folder / "reference.png" if side == "reference" else receiver / "image.png"))
                m["image"] = hashlib.sha256(raw).hexdigest()
            (target / filename).write_bytes(raw)
    (target / "pair.json").write_text(json.dumps(pair, allow_nan=False), encoding="utf8")
    result = visual.compare(target, scene, profile, eye)
    result["run"]["stage"] = pair["stage"]
    if live:
        result["run"]["live"] = pair["live"]
    return result


def matrix(gallery, root, revision, out=None, live=None, wire=None):
    require(re.fullmatch("[0-9a-f]{40}", revision), "joined SHA")
    for scene in visual.SCENES:
        try:
            inputs, ticks = schedule(gallery, scene)
        except ERRORS as error:
            for profile in visual.PROFILES:
                yield dict(scene=scene, profile=profile, status="blocked", reason=str(error))
            continue
        for profile in visual.PROFILES:
            frames = []
            for tick, shots in ticks.items():
                eyes = {}
                for eye, pose in shots.items():
                    relative = Path(scene) / profile / str(tick) / eye
                    if out is None:
                        eyes[eye] = dict(path=str(relative), shot=pose, inputs=inputs)
                        continue
                    try:
                        eyes[eye] = collect(root / relative, out / relative, gallery, scene,
                                            profile, revision, inputs, pose, eye, live, wire)
                    except ERRORS as error:
                        eyes[eye] = dict(status="blocked", reason=str(error))
                status = visual.eye_status(eyes) if out else "planned"
                frames.append(dict(tick=tick, eyes=eyes, status=status))
            worst = min((f["status"] for f in frames), key=["failed", "blocked", "review", "planned"].index)
            yield dict(scene=scene, profile=profile, status=worst, frames=frames)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("gallery", type=Path)
    parser.add_argument("revision")
    parser.add_argument("--raw", type=Path)
    parser.add_argument("--out", type=Path)
    parser.add_argument("--live", type=Path)
    parser.add_argument("--wire", type=Path, help="Relay wire directory alongside run/ "
                        "(required for live Blender). Use the peer for the observed session.")
    args = parser.parse_args()
    if args.wire and not args.live:
        parser.error("--wire requires --live")
    if bool(args.raw) != bool(args.out) or (args.live and not args.raw):
        parser.error("provide --raw and --out together to collect")
    if args.out:
        args.out.mkdir()
    rows = list(matrix(args.gallery, args.raw, args.revision, args.out, args.live, args.wire))
    print(json.dumps(dict(revision=args.revision, cells=rows), indent=2, allow_nan=False))
    sys.exit(int(any(row["status"] in ("failed", "blocked") for row in rows)))
