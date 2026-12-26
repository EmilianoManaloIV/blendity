# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline rejection and staging controls. No editor or simulated acceptance."""
from pathlib import Path
import tempfile
import unittest

import room126 as probe


class Controls(unittest.TestCase):
    source = probe.REPO / "examples/artist126/room"

    def setUp(self):
        _, meshes, self.images = probe.reference(self.source)
        self.expected = {2: meshes[10][2]}
        self.part = dict(slot=2, name="Office Ceiling", pixels="white", color=[1, 1, 1], corners=[])
        self.item = dict(asset="transient", channels=1, sections=[self.part])

    def reject(self, reason, stage=0):
        with self.assertRaisesRegex(ValueError, reason):
            probe.geometry(self.item, self.expected, self.images, stage)

    def test_unrecovered(self):
        self.reject("base map", 1)

    def test_wrong_albedo(self):
        self.part["pixels"] = probe.pixels(self.images["Assets/room/wall/albedo.png"])
        self.reject("base map", 2)

    def test_premature_map(self):
        self.part["pixels"] = probe.pixels(self.images["Assets/room/ceiling/albedo.png"])
        self.reject("base map")

    def test_wrong_color(self):
        self.part["color"] = [0.4, 1, 1]
        self.reject("wrong material color")

    def test_wrong_slot(self):
        self.part["slot"] = 1
        self.reject("sections")

    def test_missing_uv(self):
        self.item["channels"] = 0
        self.reject("UV count")

    def test_collapsed_uv(self):
        face = self.expected[2][1][0]
        self.part["corners"] = [(*face[i][:3], 0, 0) for i in (0, 1, 2, 0, 2, 3)]
        self.reject("geometry or UV")

    def test_overlapping_ceiling(self):
        face = self.expected[2][1][0]
        self.part["corners"] = [face[i] for i in (0, 1, 2, 0, 1, 3)]
        self.reject("boundary")

    def test_duplicate_triangle(self):
        self.part["corners"] = self.expected[2][1][0][:3] * 2
        self.reject("incomplete face")

    def test_stale_helpers_and_owner(self):
        request = dict(run="trial", sender=2, port=12345)
        receipt = dict(run="trial", connections=[request, dict(request, sender=3)], pid=1)
        row = dict(request=request, pid=1, stage=0, messages=50, sync=1, deletes=0, items=[], extras=["stair"])
        for reason, values in [("world actors", {}), ("wrong owners", {"extras": []}),
                               ("stale session", {"pid": 4}), ("wrong sync", {"sync": 2})]:
            with self.subTest(reason=reason), self.assertRaisesRegex(ValueError, reason):
                probe.check(self.source, receipt, [dict(row, **values), {}, {}])

    def test_orphaned_stair(self):
        request = dict(run="trial", sender=2, port=12345)
        receipt = dict(run="trial", connections=[request, dict(request, sender=3)], pid=1)
        labels, _, _ = probe.reference(self.source)
        items = [dict(id=k, label=name, parent=0 if k == 12 else parent, actor=f"{k:032x}")
                 for k, (parent, name) in labels.items()]
        row = dict(request=request, pid=1, stage=0, messages=50, sync=1, deletes=0, items=items, extras=[])
        with self.assertRaisesRegex(ValueError, "lost or replaced actor"):
            probe.check(self.source, receipt, [row, {}, {}])

    def test_environment_rejections(self):
        a, b, c = ("a"*32, "b"*32, "c"*32)
        for ids, reason in [
                ((None, b, b), "missing environment"),
                (("0"*32, b, b), "missing environment"),
                (("SkyLight_1", b, b), "missing environment"),
                ((a, a.upper(), a), "environment lifecycle"),
                ((a, b, c), "environment lifecycle"),
                ((a, c, c), "aliases owner")]:
            with self.subTest(ids=ids), self.assertRaisesRegex(ValueError, reason):
                probe.check_environment([dict(environment=i) for i in ids], [c.upper()])

    def test_extra_sky_still_rejected(self):
        request = dict(run="trial", sender=2, port=12345)
        receipt = dict(run="trial", connections=[request, dict(request, sender=3)], pid=1)
        row = dict(request=request, pid=1, stage=0, messages=48, sync=1, deletes=0, items=[],
                   environment="a"*32, extras=["/Engine/Maps/Entry.Entry:PersistentLevel.SkyLight_1"])
        with self.assertRaisesRegex(ValueError, "unexpected world actors"):
            probe.check(self.source, receipt, [row, {}, {}])

    def test_stage_once(self):
        with tempfile.TemporaryDirectory() as scratch:
            root = Path(scratch) / "fresh"
            probe.stage(root)
            module = root / "Live/Plugins/BlendityLiveLink/Source/BlendityLiveLink/Private"
            self.assertFalse((module / "HubObserve.cpp").exists())
            self.assertEqual((module / "Room126.inl").read_bytes(), (probe.HERE / "Room126.inl").read_bytes())
            lighting = (module / "LinkLighting.cpp").read_text()
            helper = (probe.HERE / "RoomEnvironment.inl").read_text()
            self.assertEqual(lighting.count(helper), 1)
            self.assertLess(lighting.index(helper), lighting.index("} // namespace BlendityLighting"))
            text = (module / "BlendityLiveLinkModule.cpp").read_text()
            self.assertIn("Client.bAutoConnect = false;", text)
            self.assertIn("Probe.Tick(Client);", text)
            with self.assertRaises(FileExistsError):
                probe.stage(root)
            (root / "ready").touch()
            with self.assertRaisesRegex(ValueError, "stale files"):
                probe.run(root, None, None, 1)

    def test_no_existing_project(self):
        with tempfile.TemporaryDirectory() as scratch:
            root = Path(scratch)
            (root / "Private.uproject").touch()
            with self.assertRaisesRegex(ValueError, "outside projects"):
                probe.stage(root / "fresh")
            self.assertFalse((root / "fresh").exists())
