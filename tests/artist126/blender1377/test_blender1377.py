# SPDX-License-Identifier: GPL-2.0-or-later
"""Portable synthetic controls for the Blender lane. No editor or sender."""

import hashlib
import json
from pathlib import Path
import runpy
import sys
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[3]))
from tools.artist126.hub.four.blender1377 import adapter
from tools.artist126.room import a126_room_fixture as fixture

RUN = "abc012"
SAVE = b"synthetic save marker"
PHASES = {"live": ("initial", "changed", "reconnect", "deleted", "saved"),
          "offline": ("reopened",), "clean": ("clean",)}


def write(path, data):
    path.write_text(json.dumps(data), encoding="utf-8")


def manifest(changed):
    data = json.loads(fixture.fixture_records()[fixture.MANIFEST])
    if changed:
        maps = data["materials"]["2"]["maps"]
        image = data["images"].pop(maps["Base_Map"])
        maps["Base_Map"] = "Assets/room/changed/albedo.png"
        image["pixels_rgb"] = [[[255 - c for c in rgb] for rgb in row] for row in image["pixels_rgb"]]
        data["images"][maps["Base_Map"]] = image
    return data


def mesh(key, data, deleted, phase):
    ramp = key == "30"
    stairs = key == "20" or (key == "10" and not deleted)
    slots = {}
    triangles = 0
    directions = {0: [2, 0, 0], 1: [0, 0, 8], 2: [0, 2, 0], 3: [0, 0, 12],
                  4: [10, 8, 10], 5: [2, 2, 4], 6: [0, 0, 8]}
    for index, mid in enumerate([5] if ramp else [0, 1 if key == "10" else 6, 2, 3] + ([4] if stairs else [])):
        mat = data["materials"][str(mid)]
        maps = {}
        for role, path in mat["maps"].items():
            image = data["images"][path]
            maps[role] = dict(texture=4 if mid == 2 else len(maps) + 1, size=[4, 4],
                              pixels=image["pixels_rgb"][::-1])
        corners = [[x, y, 3.5, x, -y] for x in (-4, 4) for y in (-2, 4)]
        slots[mat["name"]] = dict(key=mid + 1, index=index, maps=maps, directions=directions[mid], corners=corners)
        triangles += sum(directions[mid])
    uv = {"UVMap": [[0, 0], [1, 0], [0, 1]] * triangles}
    binding = ("fresh" if phase == "clean" else "live") + key
    return dict(binding=binding, owner=binding, slots=slots, uv=uv, wire=None if phase == "reopened" else uv,
                left=-.5 if ramp else (-5.75 if stairs else -4.25), right=.5 if ramp else 4.25)


def synthetic(phase, pid):
    data = manifest(phase != "initial")
    deleted = phase in ("deleted", "saved", "reopened", "clean")
    cold = phase == "reopened"
    req = dict(run=RUN, phase=phase, port=0 if cold else 9021, sender=0 if cold else 80)
    parents = {10: 0, 11: 10, 20: 0, 21: 20, 22: 21, 23: 21, 30: 0, 40: 0, 41: 0}
    if not deleted:
        parents[12] = 10
    names = {o["id"]: o["name"] for o in data["objects"].values()}
    names.update({12: "Staircase", 23: "Baked Staircase"})
    objects = {str(i): dict(name=names.get(i, str(i)), parent=parent) for i, parent in parents.items()}
    meshes = {k: mesh(k, data, deleted, phase) for k in ("10", "20", "30")}
    types = {k: "MESH" if k in meshes else "CAMERA" if k in ("40", "41") else "EMPTY" for k in objects}
    view = {k: dict(visible=True, hide_render=False, type=t, matrix=[int(i % 5 == 0) for i in range(16)]) for k, t in types.items()}
    stamps = {k: hashlib.sha256((k + str(k == "10" and deleted)).encode()).hexdigest() for k in meshes}
    durable = dict(owners={k: [t, t.lower(), ""] for k, t in types.items()}, pair="", geometry=stamps)
    report = dict(phase=phase, run=RUN, pid=pid, request=req, version="5.2.2 LTS", mirror="fresh" if phase == "clean" else "room",
                  objects=objects, meshes=meshes, durable=durable, view=view)
    if phase in ("saved", "reopened"):
        report["sha256"] = hashlib.sha256(SAVE).hexdigest()
    if not cold:
        for key, obj in objects.items():
            obj["uid"] = pid * 100 + int(key)
        epoch = "new" if phase == "clean" else "first" if phase in ("initial", "changed") else "second"
        report.update(binding=dict(session=epoch, peer="blender-" + epoch, scene="room"),
                      counts=dict(sync=1, sync_end=1, mesh=3, material=7, texture=4,
                                  delete=int(phase in ("deleted", "saved"))),
                      instances=[o["uid"] for o in objects.values()], family=[] if phase == "clean" else [pid * 100 + 12],
                      stage=2 if deleted else 1)
    return report


class BlenderLane(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.live = self.root / "live"
        self.clean = self.root / "clean"
        self.live.mkdir()
        self.clean.mkdir()

    def launch(self, mode):
        return adapter.launch(self.clean if mode == "clean" else self.live, mode,
                              self.root / "blender.exe", self.root / "prefs", RUN)

    def test_stage_without_starting_editor_or_reusing_projects(self):
        (self.root / "Assets").mkdir()
        with self.assertRaises(ValueError):
            self.launch("live")
        (self.root / "Assets").rmdir()
        args, cwd, env = self.launch("live")
        self.assertEqual(cwd, self.live)
        self.assertTrue({"-b", "--factory-startup", "--disable-autoexec"} <= set(args))
        self.assertEqual(env["BLENDITY_PREFS_DIR"], str(self.root / "prefs"))
        self.assertTrue((cwd / "bridge/blendity_livelink/__init__.py").is_file())
        with self.assertRaises(ValueError):
            self.launch("live")
        self.assertEqual(self.launch("clean")[1], self.clean)
        write(cwd / "saved.result.json", synthetic("saved", 1))
        (cwd / "room.blend").write_bytes(SAVE)
        self.assertIn("--offline-mode", self.launch("offline")[0])
        (cwd / "room.blend").write_bytes(b"foreign")
        with self.assertRaises(ValueError):
            self.launch("offline")

    def test_barrier_services_link_until_request_and_honors_abort_and_deadline(self):
        link = Mock()
        probe = SimpleNamespace(ROOT=self.live, TRIAL_ARGS=[str(self.live), "live"], LINK=link)
        (self.live / "run").write_text(RUN)
        modules = {"probe": probe, "bpy": Mock(), "adapter": adapter}
        with patch.dict(sys.modules, modules), patch.object(sys, "path", sys.path.copy()), \
                patch.object(sys, "dont_write_bytecode", True):
            native = runpy.run_path(str(adapter.HERE / "native.py"))
        req = dict(run=RUN, phase="changed", port=9000, sender=66)
        link.tick.side_effect = lambda: write(self.live / "changed.request.json", req)
        self.assertEqual(native["wait"]("changed", True), req)
        link.tick.assert_called_once()
        with patch("time.monotonic", return_value=native["DEADLINE"] + 1), self.assertRaises(ValueError):
            native["wait"]("changed")
        (self.live / "abort").touch()
        with self.assertRaises(ValueError):
            native["wait"]("changed")

    def test_reject_stale_or_networked_offline_requests(self):
        for phase, port, sender, run in [("initial", 9000, 80, "bad"), ("initial", True, 1, RUN),
                                         ("changed", 65536, 80, RUN), ("reopened", 9000, 1, RUN)]:
            with self.subTest(phase=phase, port=port), self.assertRaises(ValueError):
                write(self.live / f"{phase}.request.json", dict(run=run, phase=phase, port=port, sender=sender))
                adapter.request(self.live, phase, RUN)

    def stage(self):
        (self.root / "source").mkdir()
        write(self.root / "source/room.json", manifest(False))
        write(self.root / "changed.json", manifest(True))
        (self.live / "room.blend").write_bytes(SAVE)
        for pid, (mode, phases) in enumerate(PHASES.items(), 1):
            root = self.clean if mode == "clean" else self.live
            (root / "run").write_text(RUN)
            write(root / f"{mode}.ready", dict(pid=pid, run=RUN))
            for phase in phases:
                report = synthetic(phase, pid)
                write(root / f"{phase}.request.json", report["request"])
                write(root / f"{phase}.result.json", report)

    def test_complete_room_and_reject_single_phase_regressions(self):
        self.stage()
        self.assertIs(adapter.verify(self.live, self.clean, RUN), True)
        for phase, field, value in [
                ("changed", "durable.owners.10", ["MESH", "camera", ""]),
                ("initial", "run", "foreign"), ("initial", "version", "5.1.9"),
                ("changed", "binding.peer", "other"), ("changed", "request.sender", 87),
                ("changed", "meshes.20.slots.Office Ceiling.maps.Base_Map.pixels", []),
                ("changed", "meshes.10.slots.Floor.index", 5), ("reconnect", "binding.session", "first"),
                ("reconnect", "meshes.20.wire.UVMap", []), ("deleted", "counts.delete", 0),
                ("deleted", "instances", [112]), ("deleted", "objects.23.parent", 20),
                ("saved", "sha256", "bad"), ("reopened", "pid", 1), ("reopened", "view.10.visible", False),
                ("reopened", "meshes.20.slots.Office Ceiling.corners", []),
                ("reopened", "durable.geometry.10", "old"), ("clean", "view.30.hide_render", True),
                ("clean", "meshes.10.slots.Floor.corners", []), ("clean", "counts.delete", 1),
                ("clean", "mirror", "room"), ("clean", "binding.peer", "blender-first"),
                ("changed", "durable.geometry.20", "different"), ("deleted", "stage", 1),
                ("reopened", "view.40.matrix", [])]:
            path = (self.clean if phase == "clean" else self.live) / f"{phase}.result.json"
            raw = path.read_bytes()
            report = json.loads(raw)
            parent = report
            *keys, last = field.split(".")
            for key in keys:
                parent = parent[key]
            parent[last] = value
            write(path, report)
            with self.subTest(phase=phase, field=field), self.assertRaises(ValueError):
                adapter.verify(self.live, self.clean, RUN)
            path.write_bytes(raw)


if __name__ == "__main__":
    unittest.main()
