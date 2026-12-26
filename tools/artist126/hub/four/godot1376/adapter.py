# SPDX-License-Identifier: GPL-2.0-or-later
"""Godot lane for the four1374 coordinator. No subprocesses at import or staging."""
import hashlib
import importlib.util
import json
from pathlib import Path
import re
import shutil
import sys

HERE = Path(__file__).resolve().parent
P4 = HERE.parents[1] / "room_godot"
BRIDGE = HERE.parents[4] / "bridges/godot/addons/blendity_livelink"
SPEC = importlib.util.spec_from_file_location("godot1376_checks", P4 / "check_room.py")
checks = importlib.util.module_from_spec(SPEC)
paths = sys.path[:]
try:
    SPEC.loader.exec_module(checks)
finally:
    sys.path[:] = paths
require = checks.require
fixture = checks.fixture
PROJECT = """config_version=5
[application]
config/name="Four1376"
config/features=PackedStringArray("4.7")
[editor_plugins]
enabled=PackedStringArray("res://addons/room/plugin.cfg")
[rendering]
renderer/rendering_method="gl_compatibility"
"""
PLUGIN = """[plugin]
name="Four1376"
description="Disposable room observations"
author="Blendity"
version="1"
script="observer.gd"
"""
SCENE = '[gd_scene format=3]\n\n[node name="Trial" type="Node3D"]\n'
LIVE = ("initial", "changed", "reconnect", "deleted", "saved")


def read(path):
    return json.loads(path.read_text(encoding="utf-8"))


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def ceiling(invert):
    return bytes(v for row in fixture.CEILING_PIXELS for rgb in row
                 for v in (*[255-c if invert else c for c in rgb], 255)).hex()


def stage(root, run, mode):
    require(root.is_absolute() and root.resolve() == root and root.is_dir(), "need plain scratch directory")
    for parent in (root, *root.parents):
        require(parent.name.lower() != "assets" and not any((parent / p).exists() for p in
                ("project.godot", ".git", "Assets", "room.scene", "ProjectSettings")), "project ancestor")
    project = root / "godot"
    plugin = project / "addons/room"
    marker = root / "lane.json"
    if mode != "offline":
        require(not any(root.iterdir()), "fresh directory required")
        plugin.mkdir(parents=True)
        (root / "profile").mkdir()
        marker.write_text(json.dumps([run, mode]), encoding="utf8")
        (project / "trial.tscn").write_text(SCENE, encoding="utf8")
        (project / "project.godot").write_text(PROJECT, encoding="utf8")
        (plugin / "plugin.cfg").write_text(PLUGIN, encoding="utf8")
        shutil.copytree(BRIDGE, project / "addons/blendity_livelink")
        shutil.copyfile(P4 / "probe.gd", plugin / "probe.gd")
        shutil.copyfile(HERE / "observer.gd", plugin / "observer.gd")
    else:
        require(read(marker) == [run, "live"] and not (root / "offline.ready").exists()
                and not (root / "reopened.result.json").exists(), "wrong offline trial")
        require(read(root / "saved.result.json")["saved"] == digest(project / "trial.tscn"), "save changed")
    return project


def integrity(root):
    project = root / "godot"
    plugin = project / "addons/room"
    # Godot rewrites this file with a comment header and extra blank lines on first open.
    settings = (project / "project.godot").read_text(encoding="utf8").splitlines()
    require([line for line in settings if line.strip() and not line.startswith(";")] == PROJECT.splitlines()
            and (plugin / "plugin.cfg").read_text(encoding="utf8") == PLUGIN
            and digest(plugin / "probe.gd") == digest(P4 / "probe.gd")
            and digest(plugin / "observer.gd") == digest(HERE / "observer.gd"), "probe drift")
    copy = project / "addons/blendity_livelink"
    for path in BRIDGE.rglob("*"):
        if path.is_file():
            require(digest(path) == digest(copy / path.relative_to(BRIDGE)), "bridge drift")


def launch(root, mode, exe, prefs, run):
    require(mode in ("live", "offline", "clean") and re.fullmatch("[a-fA-F0-9]+", run), "invalid lane")
    project = stage(root, run, mode)
    integrity(root)
    env = dict(ROOM126_MODE=mode, ROOM126_DIR=str(root), ROOM126_TOKEN=run,
               ROOM126_ORIGINAL=ceiling(False), ROOM126_CHANGED=ceiling(True), BLENDITY_PREFS_DIR=str(prefs))
    for key in ("APPDATA", "LOCALAPPDATA", "XDG_DATA_HOME", "XDG_CONFIG_HOME", "XDG_CACHE_HOME", "HOME"):
        env[key] = str(root / "profile")
    return [str(exe), "--editor", "--path", str(project), "res://trial.tscn"], project, env


def observations(root, run, mode, phases):
    ready = read(root / (mode + ".ready"))
    pid = ready["pid"]
    require(ready["run"] == run and type(pid) is int and pid > 0 and
            re.fullmatch(r"4\.7\.2-stable \([^)]+\)", ready["version"]), "wrong editor")
    for phase in phases:
        req = read(root / (phase + ".request.json"))
        row = read(root / (phase + ".result.json"))
        require(row["phase"] == req["phase"] == phase and row["request"] == req
                and row["run"] == req["run"] == run and row["pid"] == pid
                and row["editor"] is True and type(req["sender"]) is type(req["port"]) is int,
                "foreign observation " + phase)
        if mode == "offline":
            require(req["port"] == req["sender"] == 0, "offline sender")
        else:
            require(0 < req["port"] == row["port"] <= 65535 and req["sender"] > 0
                    and req["sender"] != pid, "wrong sender")
        yield row


def native(row, manifest):
    phase = row["phase"]
    stage = 2 if phase in ("deleted", "saved", "clean") else 1
    counts = row["counts"]
    require(row["stage"] == stage and row["commits"] == counts["sync"] == counts["sync_end"] == 1
            and counts["mesh"] >= 3 and counts.get("delete", 0) == int(phase in ("deleted", "saved")),
            "unexpected sync or deletion " + phase)
    require(all(row["binding"][key] for key in ("peer", "session", "scene"))
            and row["title"] in ("Artist 1.2.6 Room", "room"), "invalid binding")
    nodes = checks.inventory(row, stage)
    require(set(row["meshes"]) == {"10", "20", "30"}, "wrong mesh owners")
    for key, surfaces in row["meshes"].items():
        checks.geometry(manifest, key, surfaces, stage, strict=False)
        for surface in surfaces:
            normals = surface["normals"]
            checks.vectors(normals, 3)
            require(len(normals) == len(surface["positions"]) and
                    all(abs(sum(x*x for x in vector) - 1) < .001 for vector in normals), "invalid normals")
        if key != "30":
            region = next(s["base"] for s in surfaces if s["slot"] == 2)
            require(region == dict(width=4, height=4, rgba=ceiling(phase != "initial")), "wrong ceiling region")
    return nodes


def structure(row):
    # Godot allocates @Camera3D@NN names afresh on import. Keep parent, type and owner.
    return [(parent, key, "@Camera3D" if not key and kind == "Camera3D" and
             re.fullmatch(r"@Camera3D@[0-9]+", name) else name, kind, pair)
            for parent, key, name, kind, pair in checks.hierarchy(row)]


def verify(live_root, clean_root, run):
    require(live_root.parent == clean_root.parent and live_root != clean_root, "wrong trial layout")
    for root, mode in ((live_root, "live"), (clean_root, "clean")):
        require(read(root / "lane.json") == [run, mode], "wrong trial")
        integrity(root)
    source = read(live_root.parent / "source/room.json")
    changed = read(live_root.parent / "changed.json")
    live = list(observations(live_root, run, "live", LIVE))
    initial, edit, reconnect, deleted, saved = live
    cold, = observations(live_root, run, "offline", ["reopened"])
    clean, = observations(clean_root, run, "clean", ["clean"])
    require(len({initial["pid"], cold["pid"], clean["pid"], initial["request"]["sender"]}) == 4,
            "editor process reuse")
    inventories = [native(row, source if row is initial else changed) for row in [*live, clean]]
    for row in live:
        anchor = initial if row["phase"] in ("initial", "changed") else reconnect
        require(row["scene"] == initial["scene"] and row["title"] == initial["title"]
                and row["binding"]["scene"] == initial["binding"]["scene"]
                and row["binding"] == anchor["binding"] and row["root"] == anchor["root"]
                and row["port"] == initial["port"] and row["request"]["sender"] == initial["request"]["sender"],
                "unexpected connection change")
    require(initial["binding"]["session"] != reconnect["binding"]["session"]
            and initial["root"] != reconnect["root"], "missing fresh sync")
    require(inventories[0] == inventories[1] and structure(edit) == structure(reconnect),
            "hierarchy changed during edit or reconnect")
    family = set(reconnect["family"])
    require(set(initial["family"]) <= set(edit["family"]) <= family == set(deleted["family"]) == set(saved["family"])
            and {i: n for i, n in inventories[2].items() if i not in family} == inventories[3] == inventories[4]
            and not clean["family"], "stair tracking or surviving nodes changed")
    for key, surfaces in edit["meshes"].items():
        require([dict(s, base={}) for s in initial["meshes"][key]] == [dict(s, base={}) for s in surfaces]
                and surfaces == reconnect["meshes"][key], "unrelated surface drift")
        require([s for s in surfaces if key != "10" or s["slot"] != 4] == deleted["meshes"][key],
                "surviving surface changed")
    require(clean["request"]["sender"] == initial["request"]["sender"]
            and clean["binding"]["session"] not in {initial["binding"]["session"], reconnect["binding"]["session"]}
            and clean["binding"]["scene"] == initial["binding"]["scene"], "wrong clean sender")
    require(deleted["meshes"] == saved["meshes"] == clean["meshes"] and saved["title"] == clean["title"]
            and structure(saved) == structure(clean), "save or clean import differs")
    require(saved["saved"] == cold["saved"] == digest(live_root / "godot/trial.tscn"), "scene drift")
    checks.check_reopen(dict(run=run, pid=saved["pid"], connections=[saved["request"]]), saved, cold["pid"], cold)
    return True
