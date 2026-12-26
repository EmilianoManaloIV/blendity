# SPDX-License-Identifier: GPL-2.0-or-later
"""Unity 2022 Built-in lane for the four-editor disposable room."""
import base64
import json
from pathlib import Path
import re
import runpy
import shutil

HERE = Path(__file__).resolve().parent
ROOM = HERE.parents[1] / "room"
BRIDGE = HERE.parents[4] / "bridges/unity/com.blendity.livelink"
P4 = runpy.run_path(str(ROOM / "evidence.py"))
require = P4["require"]
VERSION = "2022.3.22f1"
PHASES = ("initial", "changed", "reconnect", "deleted", "saved", "reopened", "clean")
CEILING = "Assets/room/ceiling/albedo.png"
CHANGED = "Assets/room/changed/albedo.png"


def read(path):
    return json.loads(path.read_text(encoding="utf-8"))


def launch(root, mode, exe, prefs, run):
    require(mode in ("live", "clean", "offline") and re.fullmatch("[0-9a-fA-F]+", run),
            "bad mode or run")
    require(VERSION in exe.parts and exe.name.lower() == "unity.exe", "wrong Unity")
    require(root.is_absolute() and root.resolve() == root and root.is_dir(), "need real scratch")
    for parent in root.parents:
        require(not ((parent / "Assets").is_dir() and ((parent / "ProjectSettings").is_dir()
                     or (parent / "Packages/manifest.json").exists())), "inside project")
    project = root / "unity"
    editor = project / "Assets/Editor"
    if mode == "offline":
        require((root / "run").read_text() == run and (project / "Assets/Room126.unity").is_file()
                and read(root / "saved.result.json")["run"] == run and
                not (root / "offline.ready").exists(), "missing or stale save")
        for path in (project, editor, project / "Packages", project / "ProjectSettings"):
            require(path.resolve() == path, "redirected project")
        prefs = root / "offline-prefs"
        prefs.mkdir()
    else:
        require(not any(root.iterdir()), "need empty scratch")
        (root / "run").write_text(run, encoding="ascii")
        editor.mkdir(parents=True)
        probe = (ROOM / "RoomProbe.cs").read_text(encoding="utf-8")
        declaration = "public static class RoomProbe"
        require(probe.count(declaration) == 1, "P4 probe contract changed")
        (editor / "RoomProbe.cs").write_text(probe.replace(
            declaration, "public static partial class RoomProbe"), encoding="utf-8")
        shutil.copyfile(HERE / "Four.cs", editor / "Four.cs")
        (project / "ProjectSettings").mkdir()
        packages = project / "Packages"
        shutil.copytree(BRIDGE, packages / BRIDGE.name)
        modules = ("animation audio imgui imageconversion jsonserialize physics terrain "
                   "terrainphysics ui uielements particlesystem director wind").split()
        (packages / "manifest.json").write_text(json.dumps({"dependencies": {
            "com.unity.modules." + name: "1.0.0" for name in modules}}), encoding="ascii")
    args = [exe, "-batchmode", "-projectPath", project, "-executeMethod", "RoomProbe.Four",
            "-logFile", root / (mode + ".log")]
    return list(map(str, args)), root, dict(ROOM126_DIR=str(root), FOUR_MODE=mode,
                                           BLENDITY_PREFS_DIR=str(prefs))


def manifests(parent):
    original = read(parent / "source/room.json")
    changed = read(parent / "changed.json")
    require(original["version"] == changed["version"] == 1, "room version")
    image = original["images"][CEILING]
    inverted = [[[255 - c for c in rgb] for rgb in row] for row in image["pixels_rgb"]]
    require(changed["images"][CHANGED] == dict(image, pixels_rgb=inverted), "wrong change")
    return original, dict(original, images={**original["images"], CEILING: changed["images"][CHANGED]})


def inventory(data, index, manifest):
    snap = data["snapshot"]
    items = {item["id"]: item for item in snap["items"]}
    expected = [10, 11] + ([12] if index < 3 else []) + [20, 21, 22, 23, 30, 40, 41]
    require([i["id"] for i in snap["items"]] == expected, "wrong links")
    scene = set(data["instances"])
    linked = {item["instance"] for item in items.values()}
    require(len(scene) == len(data["instances"]) == len(snap["hierarchy"]) and
            len(linked) == len(items) and linked <= scene and
            all(type(i) is int and i != 0 for i in scene), "invalid scene inventory")
    require(len(snap["geometry"]) == len(snap["scopes"]) == len(items) and
            len(data["lighting"]) == 3 and isinstance(data["collision"], list), "native inventory")
    for key, scope, payload in zip(expected, snap["scopes"], snap["geometry"]):
        require(scope.startswith(f"{key}:"), "missing owner scope")
        if key in (10, 20, 30):
            item = items[key]
            P4["geometry"](item, 1 if index < 3 else 2, manifest)
            faces = sum(s["up"] + s["down"] + s["sides"] for s in item["slots"])
            size = 20 * item["vertices"] + 4 * len(item["slots"]) + 12 * faces
            require(len(base64.b64decode(payload, validate=True)) == size, "missing geometry")
    require(len({items[k]["guid"] for k in (10, 20, 30)}) == 3, "shared mesh GUID")
    family = set(data["stairFamily"])
    if index == 0:
        require(family <= scene, "unknown stair instance")
    if index < 3:
        require(items[12]["instance"] in family, "missing stair family")
    else:
        require(family.isdisjoint(scene), "stair helper survived")
    return items


def captures(root, index):
    actual, flat, camera = [(root / f"{index}{key}.rgb").read_bytes()
                            for key in ("actual", "flat", "camera40")]
    P4["visible"](actual, flat)
    require(len(camera) == 640 * 360 * 3 and len(set(camera[::3])) >= 3, "camera 40")
    return actual, flat, camera

def verify(live_root, clean_root, run):
    original, changed = manifests(live_root.parent)
    records, links, frames = [], [], []
    for i, phase in enumerate(PHASES):
        root = clean_root if i == 6 else live_root
        mode = "clean" if i == 6 else "offline" if i == 5 else "live"
        command = read(root / f"{phase}.request.json")
        data = read(root / f"{phase}.result.json")
        snap = data["snapshot"]
        pid = data["pid"]
        require(type(pid) is int and pid > 0 and data["version"] == VERSION and
                read(root / f"{mode}.ready") == {"run": run, "pid": pid} and
                snap["pid"] == pid and snap["offline"] is (i == 5) and
                data["command"] == command and command["run"] == data["run"] == snap["run"] == run
                and command["phase"] == data["phase"] == phase, f"{phase}: stale evidence")
        if i == 5:
            require(command["port"] == command["sender"] == 0 and not data["session"] and
                    all(data[k] == 0 for k in ("sync", "deletes", "meshes", "materials", "textures")),
                    "connected offline")
        else:
            require(0 < command["port"] <= 65535 and command["sender"] > 0 and
                    pid != command["sender"] and data["scene"] and data["peer"] and data["session"]
                    and data["sync"] == 1 and data["deletes"] == int(i in (3, 4)) and
                    data["textures"] >= 4 and data["meshes"] >= 3 and data["materials"] > 0,
                    f"{phase}: transfer")
        if 0 < i < 5:
            require(all(data[k] == records[0][k] for k in ("scene", "peer", "pid")) and
                    all(command[k] == records[0]["command"][k] for k in ("port", "sender")) and
                    (data["session"] != records[-1]["session"]) == (i == 2), "wrong reconnect")
        records.append(data)
        links.append(inventory(data, i, changed if i else original))
        frames.append(captures(root, i))

    first, edit, resumed, deleted, saved, cold, clean = records
    require(len({first["pid"], cold["pid"], clean["pid"]}) == 3, "need fresh editors")
    require(clean["command"]["sender"] == first["command"]["sender"] and
            clean["scene"] == first["scene"] and clean["peer"] != first["peer"] and
            clean["session"] not in (first["session"], resumed["session"]), "wrong clean session")
    require(set(first["stairFamily"]) <= set(edit["stairFamily"]) <= set(resumed["stairFamily"])
            == set(deleted["stairFamily"]) == set(saved["stairFamily"]), "lost stair history")
    require(all(resumed[k] == deleted[k] == saved[k] for k in ("textures", "materials")) and
            0 <= deleted["meshes"] - resumed["meshes"] <= 1 and
            saved["meshes"] == deleted["meshes"], "broad resend")
    for i in range(1, 5):
        for key, item in links[i].items():
            previous = links[i-1][key]
            if i != 2:
                require(item["instance"] == previous["instance"], "object replaced")
            if key in (10, 20, 30):
                require(item["guid"] == previous["guid"], "mesh replaced")
                if i == 3 and key != 10:
                    require(item == previous, "unrelated mesh changed")
                expected = [s for s in previous["slots"] if not (
                    i == 3 and key == 10 and s["name"] == "Stair Finish")]
                if i == 1:
                    expected = [dict(s, pixels=P4["rgba"](changed["images"][CEILING]))
                                if s["name"] == "Office Ceiling" else s for s in expected]
                require(item["slots"] == expected, "surviving slots changed")
    for i in (1, 2, 4, 5, 6):
        before = records[3 if i >= 4 else 0]
        for field in ("hierarchy", "geometry", "scopes"):
            require(before["snapshot"][field] == records[i]["snapshot"][field], field)
        for field in ("collision", "lighting"):
            require(before[field] == records[i][field], field)
    for key in (20, 30):
        require(resumed["snapshot"]["geometry"][list(links[2]).index(key)] ==
                deleted["snapshot"]["geometry"][list(links[3]).index(key)], "unrelated geometry")
    receipt = dict(run=run, pid=first["pid"], connections=[first["command"], clean["command"]])
    P4["persistence"](receipt, dict(items=deleted["snapshot"]["items"], instances=deleted["instances"]),
                      cold["pid"], saved["snapshot"], cold["snapshot"])
    for key, item in links[6].items():
        prior = links[3][key]
        require(dict(item, **{k: prior[k] for k in ("instance", "guid", "owner")}) == prior,
                "clean link mismatch")
    P4["visible"](frames[1][0], frames[0][0])
    require(frames[1] == frames[2] and all(frame[:2] == frames[1][:2] for frame in frames[3:])
            and all(frame == frames[3] for frame in frames[4:]), "render changed")
    return True
