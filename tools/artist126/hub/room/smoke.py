# SPDX-License-Identifier: GPL-2.0-or-later
"""Run a disposable Blendity -> Unity smoke or recheck a completed run."""

import argparse
from contextlib import contextmanager, suppress
import math
import hashlib
import json
import os
from pathlib import Path
import secrets
import shutil
import subprocess
import sys
import time

from evidence import check, persistence, require

HERE = Path(__file__).resolve().parent
FIXTURE = HERE.parents[1] / "room/a126_room_fixture.py"
BRIDGE = HERE.parents[3] / "bridges/unity/com.blendity.livelink"
CEILING = "Assets/room/ceiling/albedo.png"


def digest(file):
    with file.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def hashes(folder):
    return {file.relative_to(folder).as_posix(): digest(file)
            for file in sorted(folder.rglob("*")) if file.is_file()}


def read(file):
    return json.loads(file.read_text(encoding="utf-8-sig"))


def publish(file, obj):
    temp = file.with_suffix(".part")
    temp.write_text(json.dumps(obj, indent=2), encoding="utf-8")
    temp.rename(file)


def fixture(action, folder):
    subprocess.run([sys.executable, "-B", FIXTURE, action, folder], check=True)


def wait(file, process, timeout, discovery=False):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if file.is_file():
            if not discovery:
                return
            try:
                data = read(file)
                if data["pid"] == process.pid and 0 < data["port"] <= 65535:
                    return data["port"]
            except (OSError, ValueError, KeyError):
                pass  # Discovery can be observed mid-write.
        if process.poll() is not None:
            raise RuntimeError(f"process {process.pid} exited before {file.name}")
        time.sleep(.1)
    raise TimeoutError(file)


def prepare(root):
    # Check resolved ancestors before writing anything, including through junctions.
    for parent in root.resolve().parents:
        require(not ((parent / "Assets").is_dir() and
                     ((parent / "ProjectSettings").is_dir() or (parent / "Packages/manifest.json").is_file())),
                f"trial must be outside Unity project {parent}")
    root.mkdir()
    fixture("prepare", root / "source")
    fixture("verify", root / "source")
    shutil.copytree(root / "source", root / "sender")
    # Embed a scratch copy so package import cannot modify the candidate.
    editor = root / "unity/Assets/Editor"
    editor.mkdir(parents=True)
    shutil.copyfile(HERE / "RoomProbe.cs", editor / "RoomProbe.cs")
    (root / "unity/ProjectSettings").mkdir()
    packages = root / "unity/Packages"
    packages.mkdir()
    package = packages / BRIDGE.name
    shutil.copytree(BRIDGE, package)
    modules = ("animation", "audio", "imgui", "imageconversion", "jsonserialize", "physics", "terrain",
               "terrainphysics", "ui", "uielements", "particlesystem", "director", "wind")
    publish(packages / "manifest.json",
            {"dependencies": {"com.unity.modules." + m: "1.0.0" for m in modules}})
    for folder in ("prefs", "trash", "cache"):
        (root / folder).mkdir()
    return hashes(root / "source")


@contextmanager
def child(args, *, abort=None, **kwargs):
    """Own exactly this Popen, including failure before the Unity entry point."""
    process = subprocess.Popen(args, **kwargs)
    try:
        yield process
    finally:
        if process.poll() is None:
            if abort is not None:
                with suppress(OSError):
                    abort.touch()
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                process.terminate()
                try:
                    process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait(timeout=5)


def send(root, sender, stage, receipt, frames, *, enable_identity=False):
    project = root / "sender"
    env = dict(os.environ, BLENDITY_PROJECT=str(project), BLENDITY_TRASH=str(root / "trash"),
               BLENDITY_PREFS_DIR=str(root / "prefs"), BLENDITY_CACHE_DIR=str(root / "cache"))
    commands = ["open " + (project / "room.scene").as_posix(), "blockout wait"]
    if enable_identity and not stage:
        commands.append("livelink identity enable")
    commands.append("livelink start 0")
    if stage:
        commands += [f"perf frames {receipt['pre_delete_frames']}", "select Staircase", "delete", "blockout wait"]
    args = [sender, "--headless-screenshot", root / f"sender{stage}.png", "--size", "420x300",
            "--frames", str(frames)]
    for command in commands:
        args += ["--cmd", command]
    with (root / f"sender{stage}.log").open("wb") as log, child(
            args, env=env, cwd=project, stdout=log, stderr=subprocess.STDOUT) as process:
        port = wait(root / "prefs/livelink.json", process, 60, True)
        started = time.monotonic()
        request = dict(run=receipt["run"], port=port, sender=process.pid)
        receipt["connections"].append(request)
        publish(root / f"connect{stage}.json", request)
        wait(root / f"{stage}.json", process, 120)
        capture_time = time.monotonic() - started
        if stage:
            wait(root / "2.json", process, 120)
        require(process.wait(timeout=180) == 0, "sender failed")
        if not stage:
            # Budget for a second handshake plus the restored texture, based on
            # observed throughput in the same project. The probe rejects early edits.
            duration = max(time.monotonic() - started, .001)
            budget = frames * (3 * capture_time + 2) / duration
            receipt["pre_delete_frames"] = min(1000000, max(frames, math.ceil(budget)))


def run(root, sender, unity, frames, persist=False):
    require(1 <= frames <= 1000000, "invalid frame budget")
    source = prepare(root)
    token = secrets.token_hex(16)
    (root / "run").write_text(token, encoding="ascii")
    receipt = dict(run=token, source=source, connections=[], sender=digest(sender), unity=digest(unity),
                   bridge=hashes(BRIDGE), probe=digest(HERE / "RoomProbe.cs"), frames=frames)
    require(hashes(root / "unity/Packages" / BRIDGE.name) == receipt["bridge"], "wrong bridge")
    args = [unity, "-batchmode", "-projectPath", root / "unity",
            "-executeMethod", "RoomProbe.Run", "-logFile", root / "unity.log"]
    env = dict(os.environ, ROOM126_DIR=str(root), BLENDITY_PREFS_DIR=str(root / "prefs"))
    env["ROOM126_PERSIST"] = "1" if persist else "0"
    if persist:
        receipt["persist"] = True
    with child(args, abort=root / "abort", cwd=root, env=env) as process:
        receipt["pid"] = process.pid
        wait(root / "ready", process, 240)
        ceiling = root / "sender" / CEILING
        ceiling.rename(root / "withheld.png")
        send(root, sender, 0, receipt, frames)
        require(not ceiling.exists(), "unexpected ceiling recovery")
        (root / "withheld.png").rename(ceiling)
        fixture("verify", root / "sender")
        send(root, sender, 1, receipt, frames)
        require(process.wait(timeout=60) == 0, "receiver failed")
        fixture("verify", root / "sender")
        receipt["evidence"] = captures(root)
        publish(root / "receipt.json", receipt)
    if persist:
        reopen(root, unity, receipt)


def reopen(root, unity, receipt):
    scene = root / "unity/Assets/Room126.unity"
    proof = dict(run=receipt["run"], scene=digest(scene), saved=digest(root / "saved.json"))
    prefs = root / "offline-prefs"
    prefs.mkdir()
    env = dict(os.environ, ROOM126_DIR=str(root), BLENDITY_PREFS_DIR=str(prefs), ROOM126_PERSIST="0")
    args = [unity, "-batchmode", "-quit", "-projectPath", root / "unity",
            "-executeMethod", "RoomProbe.Reopen", "-logFile", root / "offline.log"]
    with child(args, cwd=root, env=env) as process:
        proof["pid"] = process.pid
        require(process.wait(timeout=240) == 0, "offline receiver failed")
    proof["reopened"] = digest(root / "reopened.json")
    publish(root / "offline-receipt.json", proof)


def captures(root):
    files = ["0.json", "1.json", "2.json"] + [
        f"{stage}{mode}.{ext}" for stage in (1, 2) for mode in ("actual", "flat") for ext in ("rgb", "png")]
    return {name: digest(root / name) for name in files}


def verify(root, sender, unity, persist=False):
    fixture("verify", root / "source")
    receipt = read(root / "receipt.json")
    require(receipt["run"] == (root / "run").read_text() == (root / "ready").read_text(),
            "wrong run")
    require(receipt["sender"] == digest(sender) and receipt["unity"] == digest(unity)
            and receipt["bridge"] == hashes(BRIDGE) and receipt["probe"] == digest(HERE / "RoomProbe.cs")
            and receipt["source"] == hashes(root / "source") and receipt["evidence"] == captures(root),
            "stale build, source or capture")
    reports = [read(root / f"{stage}.json") for stage in range(3)]
    frames = [[(root / f"{stage}{mode}.rgb").read_bytes() for mode in ("actual", "flat")]
              for stage in (1, 2)]
    changed = check(read(root / "source/room.json"), receipt, reports, frames)
    if persist or receipt.get("persist"):
        require(receipt.get("persist") is True, "persistence was not requested for this trial")
        proof = read(root / "offline-receipt.json")
        require(proof["run"] == receipt["run"] and proof["scene"] == digest(root / "unity/Assets/Room126.unity")
                and proof["saved"] == digest(root / "saved.json")
                and proof["reopened"] == digest(root / "reopened.json"), "stale persistence evidence")
        persistence(receipt, reports[-1], proof["pid"], read(root / "saved.json"), read(root / "reopened.json"))
    return changed


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("run", "verify"))
    parser.add_argument("directory", type=Path)
    parser.add_argument("sender", type=Path)
    parser.add_argument("unity", type=Path)
    parser.add_argument("--frames", type=int, default=3000)
    parser.add_argument("--persist", action="store_true", help="require an offline Unity scene reopen")
    args = parser.parse_args()
    root = args.directory.resolve()
    sender = args.sender.resolve(strict=True)
    unity = args.unity.resolve(strict=True)
    if args.action == "run":
        run(root, sender, unity, args.frames, args.persist)
    print("Changed pixels before and after deletion:", verify(root, sender, unity, args.persist))
