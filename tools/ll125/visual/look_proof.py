# SPDX-License-Identifier: GPL-2.0-or-later
"""Read-only replay of one trusted 1371 pilot. A sampling check never approves images."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess

import collect
import frozen
import urp_evidence as urp
import visual
from visual import require

BLOCKERS = ("independent material and override observations", "landmarks and calibrated scene probes",
            "temporal shader consumption", "complete Look comparison", "human review")


def canonical(data):
    return json.dumps(data, sort_keys=True, separators=(",", ":"), allow_nan=False)


def controls(frame):
    """Project settings only after frozen.audit verified the raw transaction and camera."""
    shot = frame["transaction"]
    sampler = visual.sampler_evidence(shot)
    urp.exact(frame["sampler"], sampler, "stale sampler")
    sender = shot["sender"]
    tick = sender["tick"]
    require(type(tick) is int and tick in frozen.TICKS, "wrong Mansion tick")
    clock = tick * 1_000_000 // 60
    for receipt in (sender, shot["receiver"]):
        for name, value in dict(tick=tick, camera="12", evaluated_tick=tick, time_us=clock,
                                shader_time_us=clock, exposure_ev=0, view="Standard-sRGB",
                                capture_id=sender["capture_id"]).items():
            urp.exact(receipt[name], value, "applied " + name)

    src, dst = frame["source"], frame["unity"]
    require(src["run"] == dst["capture_id"] == sender["capture_id"]
            and src["camera"]["id"] == sender["camera"] and src["profile"] == "Blendity"
            and src["filtered"] is False and src["filters"] == [] and src["view"] == "Standard"
            and visual.number(src["exposure_ev"]) and src["exposure_ev"] == 0
            and visual.number(src["animation_frame"]) and src["animation_frame"] == tick
            and visual.number(src["play_time_s"]) and round(src["play_time_s"] * 1_000_000) == clock,
            "unbound reference controls")
    path = src["sampling"].copy()
    for key in ("clamp_indirect", "aperture_radius_m", "focus_distance_m"):
        require(visual.number(path[key]) and path[key] == int(path[key]), "invalid Path " + key)
        path[key] = int(path[key])
    urp.exact(path, dict(engine="Path", device="CPU", backend="Embree", width=1920, height=1080,
                         target=1, max_bounces=4, clamp_indirect=10, guiding_updates=0,
                         aperture_radius_m=0, focus_distance_m=10, denoise="off", jitter="center",
                         algorithm=sampler["reference"]["algorithm"], samples=sampler["reference"]["samples"],
                         seed=sampler["reference"]["seed"], seed_rule="pcg_hash(pixel*9781+sample*6271+1)"),
              "unverified Path settings")

    raster = dst["linear"]
    camera = raster["camera"]
    urp.unity_pass(raster, camera)
    frozen.calibration(dst["controls"])
    require(camera["profile"] == "UnityUrp" and camera["camera"] == f"Gallery_mansion_{tick}_Mono"
            and camera["quality"] == "Ultra" and raster["volumeStack"] == "None"
            and raster["volumePostExposure"] == 0 and raster["passFormat"] == "R32G32B32A32_SFloat",
            "unverified URP settings")
    settings = {key: raster[key] for key in ("msaa", "antialiasing", "postProcessing", "hdr",
                                              "passFormat", "volumeStack")}
    settings.update(renderScale=int(raster["renderScale"]), volumePostExposure=int(raster["volumePostExposure"]),
                    quality=camera["quality"], gain=int(dst["controls"]["gain"]), order=dst["controls"]["order"])
    common = dict(version=sampler["version"], policy=sampler["policy"], scene=sender["scene"],
                  eye=sender["eye"], exposure_ev=sender["exposure_ev"], view=sender["view"])
    return (canonical(dict(common, profile=src["profile"], settings=path, sampler=sampler["reference"])),
            canonical(dict(common, profile=camera["profile"], settings=settings, sampler=sampler["destination"])))


def native_check(exe, expected, payload):
    exe = exe.absolute()  # Hash and run the same path even for a bare filename.
    require(re.fullmatch(collect.verify.SHA, expected) and frozen.digest(exe) == expected,
            "wrong native probe")
    result = subprocess.run([str(exe)], input=payload, stdout=subprocess.PIPE, timeout=15, check=True)
    require(result.stdout.replace(b"\r\n", b"\n") == b"sampling-controls-only\n" + payload
            and frozen.digest(exe) == expected, "wrong native reply")


def replay(root, gallery, revision, editor, unity, native=None, native_sha=None):
    require(re.fullmatch("[0-9a-f]{40}", revision) and all(re.fullmatch(collect.verify.SHA, h)
            for h in (editor, unity)) and (native is None) == (native_sha is None), "proof inputs")
    run = root / "run"
    def check_abort():
        for folder in (run, run / "0", run / "66"):
            require(not any(folder.glob("*.abort")), "aborted pilot")

    check_abort()
    names = (*frozen.PILOT_FILES, "observed.json", "diagnostic.json")
    files = {name: frozen.digest(root / name) for name in names}
    read = collect.verify.read
    urp.exact(read(root / "build.json"), dict(editor=editor, unity=unity), "wrong pilot build")
    saved = read(root / "diagnostic.json")
    report = frozen.audit(run, gallery, version=saved["version"])
    urp.exact(saved, report, "stale pilot audit")
    stamp = dict(binary=editor, staged=files["Gallery_mansion_0_Mono.scene"])
    frozen.pilot_proof(root, gallery, report, revision, stamp, read(root / "observed.json"))
    rows = []
    for frame in report["frames"]:
        if report["version"] == 1:
            frame = dict(frame, sampler=visual.sampler_evidence(frame["transaction"]))
        rows.extend(controls(frame))
    # Challenge binds the response to the exact original files, including both images per side.
    identity = dict(joined=revision, files=files, originals=report["files"])
    challenge = hashlib.sha256(canonical(identity).encode()).hexdigest()
    payload = ("\n".join([challenge, *rows]) + "\n").encode("ascii")
    if native is not None:
        native_check(native, native_sha, payload)
    check_abort()
    require(files == {name: frozen.digest(root / name) for name in names}
            and frozen.receipts(run) == report["files"]
            and list(frozen.validate_run(run)) == [f["transaction"] for f in report["frames"]],
            "changed pilot evidence")
    return dict(version=1, status="blocked", blockers=list(BLOCKERS), identity=identity,
                challenge=challenge, native_sha256=native_sha,
                native="sampling-controls-only" if native else "unverified",
                frames=[dict(tick=tick, reference=json.loads(rows[2*i]), destination=json.loads(rows[2*i+1]))
                        for i, tick in enumerate(frozen.TICKS)])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("gallery", type=Path)
    for option in ("revision", "editor", "unity"):
        parser.add_argument("--" + option, required=True)
    parser.add_argument("--native", type=Path)
    parser.add_argument("--native-sha")
    print(canonical(replay(**vars(parser.parse_args()))))
