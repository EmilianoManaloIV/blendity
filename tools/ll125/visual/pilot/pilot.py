# SPDX-License-Identifier: GPL-2.0-or-later
"""Stage a new local Mansion diagnostic, optionally running it in a Hub slot."""
import argparse
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import time
import uuid

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[3]
sys.path.insert(0, str(HERE.parent))
import stage_jobs
import urp_evidence
from collect import png, require, schedule, verify
from ll125.calibration import calibrate

PACKAGE = Path("bridges/unity/com.blendity.livelink")
NAME = "Gallery_mansion_0_Mono"
INPUTS = dict(scene="6d566877be552eb59469f4e10a8e23f5dbcaa1be5e6426f302d57cb744574235",
              json="bdea7a440f3db389a80277abab5a263faaf26766ee9c6aceee5ac968624ad97c")
LAMP = b"""
object 999991 0 "GalleryLamp" 1
transform 2 3 2 0 0 0 1 1 1 1 0 0 0
component Light 1
  Type 1
  Mode 1
  Intensity 0.65
  Range 10
  Color 1 1 1
  Shadow_Type 2
end
end
"""


def write(path, value):
    with path.open("x", encoding="utf8") as stream:
        json.dump(value, stream, allow_nan=False, indent=2)


def git(*args):
    return subprocess.check_output(["git", *args], cwd=REPO, text=True).strip()


def mansion(gallery):
    inputs, ticks = schedule(gallery, "mansion")
    require(inputs == INPUTS, "expected gallery 1126 Mansion")
    defaults = verify.read(gallery / "mansion.json")["camera"]
    cameras = [stage_jobs.camera(ticks[t]["Mono"], defaults) for t in (0, 66)]
    require(cameras[0] == cameras[1], "expected fixed mono camera")
    body = (gallery / "mansion.scene").read_bytes()
    return stage_jobs.reference_copy(body, NAME, cameras[0]) + LAMP


def stage(root, gallery):
    scene = mansion(gallery)
    root.mkdir()
    for directory in ("run/0", "run/66", "card", "unity/Assets/Editor",
                      "unity/ProjectSettings", "unity/Packages", "prefs", "trash", "temp"):
        (root / directory).mkdir(parents=True)
    (root / (NAME + ".scene")).write_bytes(scene)
    project = root / "unity"
    settings = project / "ProjectSettings"
    (settings / "ProjectVersion.txt").write_text("m_EditorVersion: 6000.6.7f1\n")
    (settings / "ProjectSettings.asset").write_text(
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!129 &1\n"
        "PlayerSettings:\n  serializedVersion: 30\n  m_ActiveColorSpace: 1\n")
    for name in ("Editor/Card.cs", "Editor/MansionPilot.cs", "Control1125.shader"):
        shutil.copyfile(HERE / (Path(name).name + ".txt"), project / "Assets" / name)
    shutil.copyfile(HERE / "manifest.json", project / "Packages/manifest.json")
    for name in git("ls-files", "--", PACKAGE.as_posix()).splitlines():
        dest = project / "Packages" / PACKAGE.name / Path(name).relative_to(PACKAGE)
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(REPO / name, dest)
    ids = [uuid.uuid4().hex for _ in range(2)]
    write(root / "pilot.json", dict(joined=git("rev-parse", "HEAD"), inputs=INPUTS,
          scene=verify.digest(root / (NAME + ".scene")), capture_ids=ids))
    return ids


def card(folder):
    meta = verify.read(folder / "image.linear.json")
    require(meta["schema"] == 1 and meta["locked"] is False and
            meta["encoding"] == "RGB32F_LE" and meta["origin"] == "top-left" and
            meta["colorSpace"] == "Linear Rec709", "card output")
    for key, name in (("displaySha256", "image.png"), ("displayMetadataSha256", "image.png.json")):
        require(meta[key] == verify.digest(folder / name), "card " + name)
    info = verify.read(folder / "image.png.json")
    require(info["profile"] == "UnityUrp" and info["camera"] == "Controls1125" and
            info["colorSpace"] == "Linear", "card camera")
    data = urp_evidence.rgb(folder / "image.linear.rgb", meta["sha256"])
    display = png(folder / "image.png")

    def sample(x, y):
        return list(struct.unpack_from("<fff", data, 12*(1920*y+x)))

    colors = [sample(712+45*i, 770) for i in range(12)]
    obs = verify.read(folder / "project.json")
    obs.update(uv2=[sample(x, y)[0] for y in (675, 405) for x in (825, 1095)],
               sun=colors[0][:1], point=colors[1], swatches=colors[2]+colors[3],
               metallic=colors[4], roughness_squared=colors[5], reflection=colors[6],
               mirror_rgb=colors[7], alpha=sum(colors[8:], []))
    failures = calibrate.failures(obs)
    require(not failures, "1125 " + str(failures))
    for i, rgb in enumerate(colors):
        offset = 3*(770*1920+712+i*45)
        for value, byte in zip(rgb, display[offset:offset+3]):
            x = max(0, min(1, value))
            expected = 255*(12.92*x if x <= .0031308 else 1.055*x**(1/2.4)-.055)
            require(abs(expected-byte) <= 2, "card display transfer")
    return obs


def commands(root):
    return ["open " + str(root / (NAME + ".scene")), "blockout wait", "activecamera",
            "lighting mode manual", "lighting markstatic", "set Lighting.LightingMode 0",
            "set Lighting.LightmapResolution 4", "set Lighting.IndirectSamples 16",
            "set Lighting.Denoise false", "lighting seed 1126", "bake", "perf wait",
            "lighting save " + str(root / "bake"), "save " + str(root / "baked.scene"),
            "set Render.ResolutionX 1920", "set Render.ResolutionY 1080",
            "set Render.RenderEngine Path", "device cpu", "set Render.PathGuiding false",
            "set Render.Samples 1", "set Render.Denoise false",
            "set Render.ViewTransform Standard", "set Render.Exposure 0", "livelink start 0"]


def discovery(path, pid):
    info = verify.read(path)
    port = info["port"]
    require(info["protocol"] == "blendity-livelink/1" and info["app"] == "Blendity"
            and type(info["pid"]) is int and info["pid"] == pid
            and type(port) is int and 0 < port <= 65535, "foreign discovery")
    return port


def check_abort(run):
    for folder in (run, run / "0", run / "66"):
        require(not any(folder.glob("*.abort")), "aborted " + str(folder))


def check_images(run, records, ids):
    check_abort(run)
    require(len(records) == len(ids) == 2 and len(set(ids)) == 2, "shot count")
    for tick, record, nonce in zip((0, 66), records, ids):
        require(record["prepare"]["capture_id"] == nonce and record["prepare"]["tick"] == tick,
                "wrong pilot capture")
        for role, linear, display in (("sender", "reference.exr", "reference.png"),
                                      ("receiver", "receiver.linear.rgb", "receiver.png")):
            for key, name in (("linear_sha256", linear), ("display_sha256", display)):
                require(record[role][key] == verify.digest(run / str(tick) / name), name)


def wait_for(run, deadline, processes, ready):
    while True:
        check_abort(run)
        require(time.monotonic() < deadline, "pilot deadline")
        for name, proc in processes.items():
            require(proc.poll() is None, name + " exited early")
        if ready():
            return
        time.sleep(.05)


def coordinate(root, deadline, launch):
    run = root / "run"
    wait_for(run, deadline, {}, lambda: True)
    unity = launch("unity")
    waiting = dict(unity=unity)
    wait_for(run, deadline, waiting, (root / "card.ready").is_file)
    write(root / "observed.json", card(root / "card"))
    wait_for(run, deadline, waiting, lambda: True)
    sender = launch("sender")
    marker = root / "prefs/livelink.json"
    wait_for(run, deadline, dict(unity=unity, sender=sender), marker.is_file)
    write(root / "pending", discovery(marker, sender.pid))
    (root / "pending").rename(root / "port")
    wait_for(run, deadline, waiting, lambda: sender.poll() is not None)
    require(sender.returncode == 0 and (run / "66/ack.json").is_file(), "sender failed or missing ACK")
    wait_for(run, deadline, waiting, (root / "receiver.done").is_file)
    (root / "sender.exited").touch(exist_ok=False)
    wait_for(run, deadline, {}, lambda: unity.poll() is not None)
    require(unity.returncode == 0, "Unity failed")


def supervise(root, deadline, unity, editor, ids):
    run = root / "run"
    children = []
    common = {k: v for k, v in os.environ.items() if not k.startswith("BLENDITY_")}
    common.update(BLENDITY_PROJECT=str(root), BLENDITY_TRASH=str(root / "trash"),
                  BLENDITY_PREFS_DIR=str(root / "prefs"), TEMP=str(root / "temp"), TMP=str(root / "temp"))

    def launch(role):
        env = common.copy()
        if role == "unity":
            args = [str(unity), "-batchmode", "-projectPath", str(root / "unity"),
                    "-executeMethod", "MansionPilot.Run", "-logFile", str(root / "unity.log")]
            log = root / "batch.log"
        else:
            env.update(BLENDITY_MANSION_RUN=str(run), BLENDITY_REFERENCE_ID=ids[0],
                       BLENDITY_REFERENCE_ID_66=ids[1], BLENDITY_REFERENCE_SAMPLING="center-v1")
            for key in ("APPDATA", "LOCALAPPDATA"):
                (root / key).mkdir()
                env[key] = str(root / key)
            args = [str(editor), "--headless-screenshot", str(root / "editor.png"),
                    "--size", "480x320", "--frames", "1"]
            for command in commands(root):
                args += ["--cmd", command]
            log = run / "reference.log"
        write(root / (role + ".json"), args)
        with log.open("xb") as output:
            child = subprocess.Popen(args, cwd=root, env=env, stdout=output, stderr=subprocess.STDOUT)
            children.append(child)
        return child

    try:
        coordinate(root, deadline, launch)
    except BaseException:
        try:
            (run / "pilot.abort").touch()
        finally:
            # Allow each native transaction to thaw before terminating only our own children.
            for child in children:
                try:
                    child.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    child.kill()
                    child.wait()
        raise


def finish(root, gallery, ids, validate_run, audit):
    run = root / "run"
    try:
        check_images(run, validate_run(run), ids)
        result = audit(run, gallery)
        require(result["status"] == "blocked", "expected diagnostic only")
        write(root / "diagnostic.json", result)
    except BaseException:
        # Both children have exited, but downstream readers must still reject this pair.
        (run / "pilot.abort").touch()
        raise


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("gallery", type=Path)
    parser.add_argument("scratch", type=Path, help="existing trusted local parent outside the checkout")
    parser.add_argument("--live", action="store_true", help="Hub only, requires an exclusive slot")
    parser.add_argument("--unity", type=Path)
    parser.add_argument("--build", type=Path, help="joined Windows build containing revision.txt")
    parser.add_argument("--sha256", help="Hub-approved Blendity.exe digest")
    parser.add_argument("--until", type=int, help="slot end, Unix seconds")
    args = parser.parse_args()
    parent = args.scratch.resolve(strict=True)
    require(parent.is_dir() and REPO not in (parent, *parent.parents)
            and not str(parent).startswith(("//", "\\\\")), "use local disposable scratch")
    root = parent / ("pilot-" + uuid.uuid4().hex)
    if args.live:
        import transaction
        import frozen
        require(args.unity and args.build and args.sha256 and args.until, "missing live arguments")
        require(not git("status", "--porcelain"), "use a clean joined checkout")
        editor = (args.build / "dist/windows/Blendity.exe").resolve(strict=True)
        unity = args.unity.resolve(strict=True)
        revision = git("rev-parse", "HEAD")
        require((args.build / "revision.txt").read_text().strip() == revision
                and verify.digest(editor) == args.sha256, "wrong joined build")
        require(os.environ.get("MANSION_SLOT") == revision, "missing Hub slot")
    ids = stage(root, args.gallery)
    print(root, flush=True)
    if args.live:
        remaining = args.until - time.time()
        require(90 < remaining <= 3600, "invalid or expiring slot")
        deadline = time.monotonic() + min(600, remaining - 30)
        write(root / "build.json", dict(editor=args.sha256, unity=verify.digest(unity)))
        supervise(root, deadline, unity, editor, ids)
        finish(root, args.gallery, ids, transaction.validate_run, frozen.audit)
        print("Controls audited. Rendered qualification remains blocked.")


if __name__ == "__main__":
    main()
