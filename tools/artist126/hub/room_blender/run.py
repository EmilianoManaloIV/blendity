# SPDX-License-Identifier: GPL-2.0-or-later
"""Run or recheck a disposable Blendity to Blender room trial."""

import argparse
from contextlib import ExitStack
import os
from pathlib import Path
import secrets
import shutil
import subprocess
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "room"))
import smoke
from checks import check_history, check_reopen, check_stage, require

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


def verify(root, sender, blender, persist=False):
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
    if persist or "offline" in receipt or "durable" in reports[2]:
        require("offline" in receipt, "missing persistence receipt")
        evidence = receipt["offline"]
        require(evidence["blend"] == smoke.digest(root / "room.blend")
                and evidence["capture"] == smoke.digest(root / "offline.json"), "stale offline evidence")
        check_reopen(reports[2], smoke.read(root / "offline.json"), evidence["pid"],
                     {r["sender"] for r in requests})


def reopen(root, args, env):
    path = root / "room.blend"
    require(path.stat().st_size > 0 and not (root / "offline.json").exists(), "expected fresh save")
    digest = smoke.digest(path)
    with ExitStack() as restore:
        for name in ("source", "sender"):
            folder = root / name
            detached = root / (name + ".detached")
            require(not detached.exists(), "occupied scratch path")
            folder.rename(detached)
            restore.callback(detached.rename, folder)
        with (root / "offline.log").open("xb") as log, smoke.child(
                args, cwd=root, env=env, stdout=log, stderr=subprocess.STDOUT) as process:
            require(process.wait(timeout=120) == 0, "offline Blender failed")
    require(smoke.digest(path) == digest, "project changed during reopen")
    return dict(pid=process.pid, blend=digest, capture=smoke.digest(root / "offline.json"))


def run(root, sender, blender, frames, persist=False):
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
            args + (["--persist"] if persist else []), abort=root / "abort", cwd=root, env=env,
            stdout=log, stderr=subprocess.STDOUT) as process:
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
    if persist:
        offline_args = [blender, "--offline-mode", *args[1:], "--reopen"]
        receipt["offline"] = reopen(root, offline_args, env)
    receipt["captures"] = captures(root)
    smoke.publish(root / "receipt.json", receipt)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("run", "verify"))
    parser.add_argument("directory", type=Path)
    parser.add_argument("sender", type=Path)
    parser.add_argument("blender", type=Path)
    parser.add_argument("--frames", type=int, default=3000)
    parser.add_argument("--persist", action="store_true", help="require destination save and offline reopen")
    args = parser.parse_args()
    trial = args.directory.resolve()
    sender = args.sender.resolve(strict=True)
    blender = args.blender.resolve(strict=True)
    if args.action == "run":
        run(trial, sender, blender, args.frames, args.persist)
    verify(trial, sender, blender, args.persist)
    print("Blender room observations verified", trial)
