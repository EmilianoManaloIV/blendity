# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline synthetic observations only. No Unity or sender process."""
import base64
import json
from pathlib import Path
import runpy
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

HERE = Path(__file__).resolve().parent
LANE = HERE.parents[2] / "tools/artist126/hub/four/unity1375"
adapter = runpy.run_path(str(LANE / "adapter.py"))
RUN = "1234abcdef"
VERSION = "2022.3.22f1"
PHASES = ("initial", "changed", "reconnect", "deleted", "saved", "reopened", "clean")
WALL = "Assets/room/wall/albedo.png"
CEILING = "Assets/room/ceiling/albedo.png"
CHANGED = "Assets/room/changed/albedo.png"


def write(path, data):
    path.write_text(json.dumps(data), encoding="utf-8")


def image(color):
    return dict(width=4, height=4, pixels_rgb=[[color] * 4] * 4)


def surface(index, name, up, down, sides, color=None):
    size = 4 if color else 0
    pixels = base64.b64encode(bytes([*color, 255]) * 16).decode() if color else ""
    return dict(index=index, name=name, up=up, down=down, sides=sides,
                width=size, height=size, pixels=pixels)


def scene(index, pid):
    offline = index == 5
    items, geometry = [], []
    for key in [10, 11, 12, 20, 21, 22, 23, 30, 40, 41]:
        if key == 12 and index >= 3:
            continue
        slots = []
        if key in (10, 20):
            slots = [surface(0, "Floor", 2, 0, 0),
                     surface(1, "Room Walls" if key == 10 else "Room Walls Copy", 0, 0, 8, [1, 2, 3]),
                     surface(2, "Office Ceiling", 0, 2, 0, [245, 235, 225] if index else [10, 20, 30]),
                     surface(3, "Room Exterior", 2, 2, 8)]
            if key == 20 or index < 3:
                slots.append(surface(4, "Stair Finish", 6, 2, 20))
        if key == 30:
            slots = [surface(0, "Ramp Finish", 0, 2, 6)]
        guid = f"{key + 1000 * (index == 6):032x}" if slots else ""
        items.append(dict(id=key, instance=100 * pid + key, guid=guid, owner=guid, visible=True,
                          vertices=32, uv=32, slots=slots, minX=-.5 if key == 30 else -4.25,
                          maxX=.5 if key == 30 else 4.25 if len(slots) == 4 else 5.75))
        blob = bytes(32 * 20) if slots else b""
        for slot in slots:
            faces = slot["up"] + slot["down"] + slot["sides"]
            blob += struct.pack("<i", faces * 3) + struct.pack("<iii", 0, 1, 2) * faces
        geometry.append(base64.b64encode(blob).decode())
    return dict(run=RUN, pid=pid, offline=offline, sceneGuid="a" * 32, path="Assets/Room126.unity",
                items=items, hierarchy=[str(o["id"]) for o in items], geometry=geometry,
                scopes=[str(o["id"]) + ":owner" for o in items])


class RoomIdentity(unittest.TestCase):
    def test_p4_deletion_tracks_the_high_bit(self):
        # Reuse the original missing-map fixture without leaking its local imports.
        with patch.dict(sys.modules), patch.object(sys, "path", [str(adapter["ROOM"]), *sys.path]):
            sys.modules.pop("evidence", None)
            sys.modules.pop("smoke", None)
            synthetic = runpy.run_path(str(adapter["ROOM"] / "test_smoke.py"))["synthetic"]
        manifest = dict(version=1, images={WALL: image([1, 2, 3]), CEILING: image([10, 20, 30])})
        receipt, reports, frames = synthetic(manifest)
        removed, kept = (1 << 64) - 1, (1 << 63) - 1
        ids = {112: removed, 110: kept}
        for report in reports:
            for item in report["items"]:
                item["instance"] = ids.get(item["instance"], item["instance"])
            for key in ("instances", "stairFamily"):
                report[key] = [ids.get(n, n) for n in report[key]]
        check = adapter["P4"]["check"]
        check(manifest, receipt, reports, frames)
        reports[2]["instances"].append(removed)
        with self.assertRaises(ValueError):
            check(manifest, receipt, reports, frames)
        reports[2]["instances"].pop()
        reports[1]["stairFamily"][1] = 201.0
        with self.assertRaises(ValueError):
            check(manifest, receipt, reports, frames)

    def test_p4_offline_renumbering_requires_native_integer_ids(self):
        saved, cold = scene(4, 11), scene(5, 22)
        receipt = dict(run=RUN, pid=11, connections=[dict(sender=77)])
        final = dict(items=saved["items"], instances=[item["instance"] for item in saved["items"]])
        check = adapter["P4"]["persistence"]
        cold["items"][0]["instance"] = (1 << 64) - 1
        cold["items"][1]["instance"] = (1 << 63) - 1
        check(receipt, final, 22, saved, cold)
        for value in (0, False, True, 23.0, "45", -(1 << 31) - 1, 1 << 64):
            cold["items"][0]["instance"] = value
            with self.subTest(value=value), self.assertRaises(ValueError):
                check(receipt, final, 22, saved, cold)


class Scratch(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(dir=HERE)
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.live = self.root / "live"
        self.live.mkdir()
        self.exe = self.root / VERSION / "Editor/Unity.exe"

    def launch(self, mode="live", exe=None):
        return adapter["launch"](self.live, mode, exe or self.exe, self.root / "prefs", RUN)

    def test_only_new_scratch_2022_and_held_offline_restart(self):
        with self.assertRaises(ValueError):
            self.launch(exe=self.root / "6000/Editor/Unity.exe")
        args, cwd, env = self.launch()
        self.assertIn("RoomProbe.Four", args)
        self.assertNotIn("-nographics", args)
        self.assertEqual(cwd, self.live)
        self.assertEqual(env["ROOM126_DIR"], str(self.live))
        assets = self.live / "unity/Assets"
        self.assertEqual((assets / "Editor/Four.cs").read_bytes(), (LANE / "Four.cs").read_bytes())
        with self.assertRaises(ValueError):
            self.launch("clean")
        with self.assertRaises(ValueError):
            self.launch("offline")
        (assets / "Room126.unity").touch()
        write(self.live / "saved.result.json", dict(run=RUN))
        _, _, cold = self.launch("offline")
        self.assertNotEqual(env["BLENDITY_PREFS_DIR"], cold["BLENDITY_PREFS_DIR"])
        self.assertEqual(cold["FOUR_MODE"], "offline")

    def test_declines_nested_projects(self):
        (self.root / "Assets").mkdir()
        (self.root / "ProjectSettings").mkdir()
        with self.assertRaises(ValueError):
            self.launch()
        self.assertFalse(any(self.live.iterdir()))


class Observations(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(dir=HERE)
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        self.live, self.clean = root / "live", root / "clean"
        for folder in (root / "source", self.live, self.clean):
            folder.mkdir()
        write(root / "source/room.json", dict(version=1, images={
            WALL: image([1, 2, 3]), CEILING: image([10, 20, 30])}))
        write(root / "changed.json", dict(version=1, images={
            WALL: image([1, 2, 3]), CHANGED: image([245, 235, 225])}))
        for i, phase in enumerate(PHASES):
            offline = i == 5
            folder = self.clean if i == 6 else self.live
            mode, pid = ("clean", 33) if i == 6 else ("offline", 22) if offline else ("live", 11)
            write(folder / f"{mode}.ready", dict(pid=pid, run=RUN))
            command = dict(run=RUN, phase=phase, port=0 if offline else 9100, sender=0 if offline else 77)
            write(folder / f"{phase}.request.json", command)
            snapshot = scene(i, pid)
            result = dict(run=RUN, phase=phase, pid=pid, version=VERSION, command=command,
                          scene="" if offline else "room", peer="" if offline else mode,
                          session="" if offline else "first" if i < 2 else "again" if i < 5 else "fresh",
                          sync=int(not offline), deletes=int(i in (3, 4)), textures=0 if offline else 4,
                          meshes=0 if offline else 3, materials=0 if offline else 12, snapshot=snapshot,
                          instances=[o["instance"] for o in snapshot["items"]],
                          stairFamily=[1112] if i < 5 else [], lighting=["10", "20", "30"], collision=[])
            write(folder / f"{phase}.result.json", result)
            actual = bytes(range(192)) * 256
            (folder / f"{i}actual.rgb").write_bytes(actual if i else actual[::-1])
            (folder / f"{i}flat.rgb").write_bytes(bytes(len(actual)))
            (folder / f"{i}camera40.rgb").write_bytes(bytes(range(256)) * 2700)

    def verify(self):
        return adapter["verify"](self.live, self.clean, RUN)

    def test_four_inventory_preserves_signed_and_full_width_stair_ids(self):
        manifest = json.loads((self.live.parent / "source/room.json").read_bytes())
        for stair, kept in ((-(1 << 31), -1), ((1 << 64) - 1, (1 << 63) - 1)):
            data = json.loads((self.live / "initial.result.json").read_bytes())
            ids = {1112: stair, 1123: kept}
            for item in data["snapshot"]["items"]:
                item["instance"] = ids.get(item["instance"], item["instance"])
            data["instances"] = [ids.get(n, n) for n in data["instances"]]
            data["stairFamily"] = [stair]
            adapter["inventory"](data, 0, manifest)
            data["stairFamily"] = [kept]
            with self.assertRaises(ValueError):
                adapter["inventory"](data, 0, manifest)

    def test_four_cold_link_cannot_alias_an_integer_with_a_float(self):
        data = json.loads((self.live / "reopened.result.json").read_bytes())
        item = data["snapshot"]["items"][0]
        item["instance"] = float(item["instance"])
        with self.assertRaises(ValueError):
            adapter["inventory"](data, 5, adapter["manifests"](self.live.parent)[1])

    def test_reconnect_delete_cold_and_new_project_with_distinct_guids(self):
        self.assertIs(self.verify(), True)

    def test_rejects_stale_run_wrong_reconnect_and_false_deletion(self):
        for phase, delta in (("changed", dict(run="dead")), ("reconnect", dict(session="first")),
                             ("deleted", dict(deletes=0)), ("deleted", dict(stairFamily=[1112, 1123])),
                             ("saved", dict(pid=33)), ("reopened", dict(sync=1)),
                             ("clean", dict(session="again")), ("clean", dict(scene="another")),
                             ("clean", dict(collision=["orphan"]))):
            path = (self.clean if phase == "clean" else self.live) / f"{phase}.result.json"
            original = path.read_bytes()
            write(path, dict(json.loads(original), **delta))
            with self.subTest(phase=phase, delta=delta), self.assertRaises(ValueError):
                self.verify()
            path.write_bytes(original)

    def test_rejects_wrong_ceiling_ownership_cold_uv_and_clean_scope(self):
        for phase, change in (
                ("changed", lambda s: s["items"][0]["slots"][2].update(pixels="")),
                ("saved", lambda s: s.update(sceneGuid="b" * 32)),
                ("reopened", lambda s: s["geometry"].__setitem__(0, "")),
                ("clean", lambda s: s["scopes"].pop())):
            path = (self.clean if phase == "clean" else self.live) / f"{phase}.result.json"
            original = path.read_bytes()
            data = json.loads(original)
            change(data["snapshot"])
            write(path, data)
            with self.subTest(phase=phase), self.assertRaises(ValueError):
                self.verify()
            path.write_bytes(original)

    def test_incomplete_pre_delete_geometry_cannot_match_itself(self):
        for phase in PHASES[:3]:
            path = self.live / f"{phase}.result.json"
            data = json.loads(path.read_bytes())
            data["snapshot"]["geometry"][0] = ""
            write(path, data)
        with self.assertRaises(ValueError):
            self.verify()

    def test_rejects_flat_cold_render_and_different_clean_camera(self):
        for path in (self.live / "5actual.rgb", self.clean / "6camera40.rgb"):
            original = path.read_bytes()
            path.write_bytes(bytes(len(original)) if "actual" in path.name else original[::-1])
            with self.subTest(path=path), self.assertRaises(ValueError):
                self.verify()
            path.write_bytes(original)
