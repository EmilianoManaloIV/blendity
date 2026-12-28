# SPDX-License-Identifier: GPL-2.0-or-later
"""Run or recheck a disposable Godot editor transfer using the 1163 sender."""

import argparse
import os
from pathlib import Path
import secrets
import shutil
import subprocess
import sys

from check_room import check, check_reopen, require

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "room"))
import smoke

BRIDGE = HERE.parents[3] / "bridges/godot/addons/blendity_livelink"
ADDON = Path("addons/blendity_livelink")
PROBE = Path("addons/room/probe.gd")
PROJECT = """config_version=5
[application]
config/name="Room1283"
[editor_plugins]
enabled=PackedStringArray("res://addons/room/plugin.cfg")
[rendering]
renderer/rendering_method="gl_compatibility"
"""
PLUGIN = """[plugin]
name="Room1283"
description="Disposable Live Link capture"
author="Blendity"
version="1"
script="probe.gd"
"""


def prepare(root):
    for parent in root.resolve().parents:
        require(not any((parent / p).exists() for p in
                        ("project.godot", ".git", "Assets", "room.scene", "ProjectSettings"))
                and parent.name.lower() != "assets", f"project ancestor {parent}")
    root.mkdir()
    smoke.fixture("prepare", root / "source")
    smoke.fixture("verify", root / "source")
    shutil.copytree(root / "source", root / "sender")
    project = root / "godot"
    shutil.copytree(BRIDGE, project / ADDON)
    (project / PROBE).parent.mkdir()
    shutil.copyfile(HERE / "probe.gd", project / PROBE)
    (project / PROBE.with_name("plugin.cfg")).write_text(PLUGIN, encoding="utf8")
    (project / "project.godot").write_text(PROJECT, encoding="utf8")
    (project / "trial.tscn").write_text('[gd_scene format=3]\n\n[node name="Trial" type="Node3D"]\n',
                                         encoding="utf8")
    for name in ("cache", "prefs", "trash", "profile"):
        (root / name).mkdir()


def identity(root, sender, godot):
    project = root / "godot"
    bridge = smoke.hashes(BRIDGE)
    copied = smoke.hashes(project / ADDON)
    require(all(copied.get(k) == v for k, v in bridge.items())
            and all(k.endswith(".uid") for k in copied.keys() - bridge.keys()), "wrong bridge")
    require(smoke.digest(HERE / "probe.gd") == smoke.digest(project / PROBE), "wrong probe")
    return dict(source=smoke.hashes(root / "source"), bridge=bridge, sender=smoke.digest(sender),
                godot=smoke.digest(godot), probe=smoke.digest(HERE / "probe.gd"),
                runner=smoke.digest(HERE / "godot_room.py"), sender_script=smoke.digest(Path(smoke.__file__)))


def evidence(root):
    return {name: smoke.digest(root / name) for name in
            ("ready", "connect0.json", "connect1.json", "0.json", "1.json", "2.json")}


def reopen(root, args, env, receipt):
    project = root / "godot"
    report = root / "offline.json"
    require(not report.exists(), "stale offline capture")
    with (root / "offline.log").open("xb") as log, smoke.child(
            args, cwd=project, env=dict(env, ROOM126_MODE="offline"),
            stdout=log, stderr=subprocess.STDOUT, abort=root / "abort") as editor:
        require(editor.wait(timeout=180) == 0, "offline editor failed")
    require(receipt["saved"] == smoke.digest(project / "trial.tscn"), "scene changed during reopen")
    smoke.publish(root / "persistence.json", dict(pid=editor.pid, report=smoke.digest(report),
                                                  receipt=smoke.digest(root / "receipt.json")))


def run(root, sender, godot, frames, persist=False):
    require(1 <= frames <= 1000000, "invalid frame budget")
    prepare(root)
    receipt = dict(run=secrets.token_hex(16), connections=[], frames=frames, identity=identity(root, sender, godot))
    project = root / "godot"
    env = dict(os.environ, ROOM126_MODE="save" if persist else "live",
               ROOM126_DIR=str(root), ROOM126_TOKEN=receipt["run"],
               BLENDITY_PREFS_DIR=str(root / "prefs"))
    for key in ("APPDATA", "LOCALAPPDATA", "XDG_DATA_HOME", "XDG_CONFIG_HOME", "XDG_CACHE_HOME", "HOME"):
        env[key] = str(root / "profile")
    args = [godot, "--editor", "--path", project, "res://trial.tscn"]
    with (root / "godot.log").open("wb") as log, smoke.child(
            args, cwd=project, env=env, stdout=log, stderr=subprocess.STDOUT, abort=root / "abort") as editor:
        receipt["pid"] = editor.pid
        smoke.wait(root / "ready", editor, 180)
        require(smoke.read(root / "ready")["pid"] == editor.pid, "unexpected editor")
        ceiling = root / "sender" / smoke.CEILING
        ceiling.rename(root / "withheld.png")
        smoke.send(root, sender, 0, receipt, frames)
        require(not ceiling.exists(), "premature recovery")
        (root / "withheld.png").rename(ceiling)
        smoke.fixture("verify", root / "sender")
        smoke.send(root, sender, 1, receipt, frames)
        require(editor.wait(timeout=60) == 0, "Godot failed")
    receipt["evidence"] = evidence(root)
    if persist:
        receipt["saved"] = smoke.digest(project / "trial.tscn")
    smoke.publish(root / "receipt.json", receipt)
    if persist:
        reopen(root, args, env, receipt)


def verify(root, sender, godot, strict, persist=False):
    receipt = smoke.read(root / "receipt.json")
    smoke.fixture("verify", root / "source")
    smoke.fixture("verify", root / "sender")
    require(identity(root, sender, godot) == receipt["identity"] and evidence(root) == receipt["evidence"]
            and smoke.read(root / "ready")["pid"] == receipt["pid"]
            and [smoke.read(root / f"connect{i}.json") for i in range(2)] == receipt["connections"],
            "trial changed")
    reports = [smoke.read(root / f"{i}.json") for i in range(3)]
    check(smoke.read(root / "source/room.json"), receipt, reports, strict)
    require(not persist or "saved" in receipt, "trial did not request persistence")
    if "saved" in receipt:
        proof = smoke.read(root / "persistence.json")
        require(proof["receipt"] == smoke.digest(root / "receipt.json")
                and proof["report"] == smoke.digest(root / "offline.json")
                and receipt["saved"] == smoke.digest(root / "godot/trial.tscn"), "persistence evidence changed")
        check_reopen(receipt, reports[-1], proof["pid"], smoke.read(root / "offline.json"))
        print("Saved scene verified in offline Godot editor", proof["pid"])
    for report in reports:
        surfaces = [s for mesh in report["meshes"].values() for s in mesh]
        print("Stage", report["stage"], "UV2 surfaces", sum(bool(s["uv2"][0]) for s in surfaces), "/", len(surfaces))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("run", "verify"))
    for name in ("directory", "sender", "godot"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--frames", type=int, default=3000)
    parser.add_argument("--require-uv2", action="store_true")
    parser.add_argument("--persist", action="store_true", help="save and reopen, or require that evidence")
    args = parser.parse_args()
    paths = args.directory.resolve(), args.sender.resolve(strict=True), args.godot.resolve(strict=True)
    if args.action == "run":
        run(*paths, args.frames, args.persist)
    verify(*paths, args.require_uv2, args.persist)
