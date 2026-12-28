# SPDX-License-Identifier: GPL-2.0-or-later
"""Blender lane for four1374. Launch builds a command, never starts a process."""

from hashlib import sha256
from importlib.util import module_from_spec, spec_from_file_location
import json
import math
from pathlib import Path
import re
import shutil

HERE = Path(__file__).resolve().parent
P4 = HERE.parents[1] / "room_blender"
BRIDGE = HERE.parents[4] / "bridges/blender/blendity_livelink"
_spec = spec_from_file_location("blender1377_checks", P4 / "checks.py")
checks = module_from_spec(_spec)
_spec.loader.exec_module(checks)
require = checks.require
PHASES = {"live": ("initial", "changed", "reconnect", "deleted", "saved"),
          "offline": ("reopened",), "clean": ("clean",)}


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def digest(path):
    return sha256(path.read_bytes()).hexdigest()


def package(folder):
    return {p.relative_to(folder).as_posix(): digest(p) for p in folder.rglob("*")
            if p.is_file() and "__pycache__" not in p.parts and p.suffix != ".pyc"}


def launch(root, mode, exe, prefs, run):
    require(mode in PHASES and re.fullmatch("[0-9a-fA-F]+", run), "invalid launch")
    require(all(p.is_absolute() for p in (root, exe, prefs)) and root.resolve() == root,
            "use absolute scratch paths")
    for parent in root.parents:
        require(not any((parent / p).exists() for p in (".git", "Assets", "project.godot", "room.scene"))
                and not any(parent.glob("*.blend")) and not any(parent.glob("*.uproject")), "project ancestor")
    bridge = root / "bridge" / BRIDGE.name
    if mode == "offline":
        require((root / "run").read_text() == run and not (root / "offline.ready").exists(),
                "wrong trial or repeated reopen")
        saved = read(root / "saved.result.json")
        require(saved["run"] == run and saved["sha256"] == digest(root / "room.blend"), "changed save")
    else:
        require(not any(root.iterdir()), "fresh lane required")
        shutil.copytree(BRIDGE, bridge, ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))
        (root / "run").write_text(run, encoding="ascii")
        for folder in ("config", "scripts", "temp"):
            (root / folder).mkdir()
    require(package(bridge) == package(BRIDGE), "wrong staged bridge")
    env = dict(BLENDITY_PREFS_DIR=str(prefs), BLENDER_USER_CONFIG=str(root / "config"),
               BLENDER_USER_SCRIPTS=str(root / "scripts"))
    env.update({k: str(root / "temp") for k in ("TMP", "TEMP", "TMPDIR")})
    args = [str(exe), "-b", "--factory-startup", "--disable-autoexec", "--python-exit-code", "1"]
    if mode == "offline":
        args.append("--offline-mode")
    return args + ["-P", str(HERE / "native.py"), "--", str(root), mode], root, env


def request(root, phase, run):
    req = read(root / f"{phase}.request.json")
    port, sender = req["port"], req["sender"]
    require(req["run"] == run and req["phase"] == phase and type(port) is type(sender) is int
            and ((port == sender == 0) if phase == "reopened" else (0 < port <= 65535 and sender > 0)),
            f"invalid {phase} request")
    return req


def observe_check(report, phase, manifest):
    require(report["stage"] == (2 if phase in ("deleted", "saved", "clean") else 1), "wrong stage")
    meshes = report["meshes"]
    require(set(meshes) == {"10", "20", "30"}, "wrong meshes")
    for key, expected in zip(("10", "20", "30"), (24 if phase in ("deleted", "saved", "clean") else 52, 52, 8)):
        slots = meshes[key]["slots"]
        require(sum(sum(s["directions"]) for s in slots.values()) == expected, f"{key} triangles")
    if phase != "clean":
        checks.check_stage(report, 2 if phase in ("deleted", "saved") else 1, manifest)
        return
    # Fresh sync has no delete event or historical stair family. Compare all
    # remaining surface and object evidence to the validated live final below.
    counts = report["counts"]
    require(counts["sync"] == counts["sync_end"] == 1 and not counts.get("delete")
            and counts["mesh"] >= 3 and counts["material"] >= 7 and counts["texture"] >= 3,
            "wrong clean sync")
    checks.check_inventory(report["objects"], 2)
    ids = [o["uid"] for o in report["objects"].values()]
    require(not report["family"] and len(set(ids)) == len(ids) and sorted(ids) == sorted(report["instances"]),
            "clean helpers")
    require(len({m["binding"] for m in meshes.values()}) == 3, "clean mesh sharing")
    for key, mesh in meshes.items():
        checks.check_mesh(mesh, key, 2, manifest)


def comparable(report):
    # Fresh mirrors allocate new object session IDs and mesh binding UUIDs.
    return ({k: (v["name"], v["parent"]) for k, v in report["objects"].items()},
            {k: {f: v for f, v in m.items() if f not in ("binding", "owner", "wire")}
             for k, m in report["meshes"].items()}, report["durable"], report["view"])


def verify(live_root, clean_root, run):
    require(live_root != clean_root and live_root.parent == clean_root.parent, "wrong lanes")
    initial = read(live_root.parent / "source/room.json")
    changed = read(live_root.parent / "changed.json")
    reports = {}
    pids = set()
    for mode, phases in PHASES.items():
        root = clean_root if mode == "clean" else live_root
        ready = read(root / f"{mode}.ready")
        pid = ready["pid"]
        require(type(pid) is int and pid > 0 and pid not in pids and ready["run"] == run
                and (root / "run").read_text() == run and not (root / "abort").exists(), "wrong process")
        pids.add(pid)
        for phase in phases:
            r = reports[phase] = read(root / f"{phase}.result.json")
            req = request(root, phase, run)
            require(r["pid"] == pid and r["run"] == run and r["phase"] == phase and r["request"] == req
                    and r["version"].startswith("5.2."), f"wrong {phase} provenance")
            if phase != "reopened":
                observe_check(r, phase, initial if phase == "initial" else changed)
    return compare(reports, live_root)


def compare(reports, live_root):
    first, edit, again, final, saved, cold, clean = (reports[k] for k in
        ("initial", "changed", "reconnect", "deleted", "saved", "reopened", "clean"))
    sender = first["request"]["sender"]
    require(sender not in {r["pid"] for r in reports.values()} and all(r["request"]["sender"] == sender for r in (edit, again, final, saved, clean))
            and len({r["request"]["port"] for r in (first, edit, again, final, saved)}) == 1, "sender drift")
    require(all(r["version"] == first["version"] for r in reports.values()), "version drift")
    checks.check_history([first, again, final])
    checks.check_history([edit, again, final])
    require(first["binding"] == edit["binding"] and edit["objects"] == first["objects"]
            and set(first["family"]) <= set(edit["family"]), "unexpected reconnect")
    require(edit["meshes"] == again["meshes"], "reconnect changed mesh or maps")
    geometry = first["durable"]["geometry"]
    require(geometry.keys() == first["meshes"].keys() and all(geometry.values())
            and geometry == edit["durable"]["geometry"] == again["durable"]["geometry"],
            "geometry changed during material edit or reconnect")
    require(all(geometry[k] == final["durable"]["geometry"][k] for k in ("20", "30"))
            and geometry["10"] != final["durable"]["geometry"]["10"], "wrong geometry after deletion")
    for key, mesh in first["meshes"].items():
        for name, slot in mesh["slots"].items():
            after = edit["meshes"][key]["slots"][name]
            if name == "Office Ceiling":
                require(after["maps"]["Base_Map"]["pixels"] != slot["maps"]["Base_Map"]["pixels"],
                        "ceiling unchanged")
            else:
                require(after == slot, "unrelated material changed")
    for r in reports.values():
        require(r["view"].keys() == r["objects"].keys(), "missing view evidence")
        require(r["durable"]["owners"] == {k: first["durable"]["owners"][k] for k in r["objects"]}
                and r["durable"]["pair"] == first["durable"]["pair"], "changed durable ownership")
        for key, view in r["view"].items():
            require(view == first["view"][key] and view["type"] == r["durable"]["owners"][key][0]
                    and len(view["matrix"]) == 16 and all(math.isfinite(v) for v in view["matrix"]),
                    "view changed")
            if key in r["meshes"]:
                require(view["visible"] is True and view["hide_render"] is False, "hidden mesh")
    require(all(saved[k] == final[k] for k in ("binding", "objects", "meshes", "durable", "mirror",
                                               "instances", "family", "counts")), "save drift")
    require(saved["sha256"] == cold["sha256"] == digest(live_root / "room.blend"), "wrong file")
    checks.check_reopen(final, cold, cold["pid"], {sender})
    for field in ("session", "peer"):
        require(clean["binding"][field] and clean["binding"][field] not in
                (first["binding"][field], again["binding"][field]), "stale clean connection")
    require(clean["mirror"] and clean["mirror"] != final["mirror"]
            and comparable(clean) == comparable(cold), "clean import differs")
    return True
