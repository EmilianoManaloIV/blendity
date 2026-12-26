# SPDX-License-Identifier: GPL-2.0-or-later
"""Run or recheck a disposable Blendity to Blender room trial."""

import argparse
import os
from pathlib import Path
import secrets
import shutil
import subprocess
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "room"))
import smoke
from checks import check_history, check_stage, require

BRIDGE = HERE.parents[3] / "bridges/blender/blendity_livelink"


def prepare(root):
    for parent in root.resolve().parents:
        require(not any((parent / marker).exists() for marker in
                        (".git", "Assets", "project.godot", "room.scene"))
                and not any(parent.glob("*.blend")) and not any(parent.glob("*.uproject")),
                f"use a scratch directory outside projects ({parent})")
    root.mkdir()
    smoke.fixture("prepare", root / "source")
    smoke.fixture("verify", root / "source")
    shutil.copytree(root / "source", root / "sender")
    shutil.copytree(BRIDGE, root / "bridge" / BRIDGE.name, ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))
    for name in ("prefs", "trash", "cache", "config", "scripts", "temp"):
        (root / name).mkdir()


def inputs(root, sender, blender):
    package = root / "bridge" / BRIDGE.name
    files = {p.name: smoke.digest(p) for p in BRIDGE.iterdir() if p.is_file() and p.suffix != ".pyc"}
    require(files and files == smoke.hashes(package), "bridge mismatch")
    scripts = [HERE / name for name in ("run.py", "checks.py", "probe.py")]
    scripts.extend([Path(smoke.__file__), HERE.parent / "room/evidence.py", smoke.FIXTURE])
    return dict(sender=smoke.digest(sender), blender=smoke.digest(blender), bridge=files,
                scripts={p.name: smoke.digest(p) for p in scripts}, source=smoke.hashes(root / "source"))


def captures(root):
    return {name: smoke.digest(root / name) for name in
            ("connect0.json", "connect1.json", "0.json", "1.json", "2.json")}


def verify(root, sender, blender):
    receipt = smoke.read(root / "receipt.json")
    smoke.fixture("verify", root / "source")
    smoke.fixture("verify", root / "sender")
    require(receipt["inputs"] == inputs(root, sender, blender) and receipt["captures"] == captures(root),
            "stale build, script, source or capture")
    token = receipt["run"]
    require(token and token == (root / "run").read_text() == (root / "ready").read_text(), "wrong trial")
    requests = [smoke.read(root / f"connect{i}.json") for i in range(2)]
    require(requests == receipt["connections"] and receipt["pid"] > 0
            and requests[0]["sender"] != requests[1]["sender"], "wrong process history")
    manifest = smoke.read(root / "source/room.json")
    reports = [smoke.read(root / f"{i}.json") for i in range(3)]
    for stage, report in enumerate(reports):
        request = requests[min(stage, 1)]
        require(request["run"] == token and 0 < request["port"] <= 65535 and request["sender"] > 0
                and request["sender"] != receipt["pid"] and report["request"] == request
                and report["stage"] == stage and report["pid"] == receipt["pid"], "stale snapshot")
        check_stage(report, stage, manifest)
    check_history(reports)


def run(root, sender, blender, frames):
    require(1 <= frames <= 1000000, "invalid frame budget")
    prepare(root)
    token = secrets.token_hex(16)
    (root / "run").write_text(token, encoding="ascii")
    receipt = dict(run=token, inputs=inputs(root, sender, blender), frames=frames, connections=[])
    env = dict(os.environ, BLENDITY_PREFS_DIR=str(root / "prefs"), BLENDER_USER_CONFIG=str(root / "config"),
               BLENDER_USER_SCRIPTS=str(root / "scripts"), TMP=str(root / "temp"), TEMP=str(root / "temp"),
               TMPDIR=str(root / "temp"))
    args = [blender, "-b", "--factory-startup", "--disable-autoexec", "--python-exit-code", "1",
            "-P", HERE / "probe.py", "--", root]
    with (root / "blender.log").open("wb") as log, smoke.child(
            args, abort=root / "abort", cwd=root, env=env, stdout=log, stderr=subprocess.STDOUT) as process:
        receipt["pid"] = process.pid
        smoke.wait(root / "ready", process, 120)
        ceiling = root / "sender" / smoke.CEILING
        withheld = root / "withheld.png"
        ceiling.rename(withheld)
        smoke.send(root, sender, 0, receipt, frames)
        require(not ceiling.exists(), "unexpected ceiling recovery")
        withheld.rename(ceiling)
        smoke.fixture("verify", root / "sender")
        smoke.send(root, sender, 1, receipt, frames)
        require(process.wait(timeout=60) == 0, "Blender failed")
    receipt["captures"] = captures(root)
    smoke.publish(root / "receipt.json", receipt)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("run", "verify"))
    parser.add_argument("directory", type=Path)
    parser.add_argument("sender", type=Path)
    parser.add_argument("blender", type=Path)
    parser.add_argument("--frames", type=int, default=3000)
    args = parser.parse_args()
    trial = args.directory.resolve()
    sender = args.sender.resolve(strict=True)
    blender = args.blender.resolve(strict=True)
    if args.action == "run":
        run(trial, sender, blender, args.frames)
    verify(trial, sender, blender)
    print("Blender room observations verified", trial)
