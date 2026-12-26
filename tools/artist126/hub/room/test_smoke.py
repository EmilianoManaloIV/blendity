# SPDX-License-Identifier: GPL-2.0-or-later
"""Synthetic observations for the verifier only. Never write a live receipt."""

import base64
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import evidence
import smoke


def item(key, slots):
    guid = f"{key:032x}"
    return dict(id=key, guid=guid, owner=guid, instance=key + 100, visible=True,
                vertices=32, uv=32, slots=slots, minX=-.5 if key == 30 else -4.25,
                maxX=.5 if key == 30 else 4.25 if len(slots) == 4 else 5.75)


def surface(index, name, faces, pixels=""):
    return dict(index=index, name=name, up=faces[0], down=faces[1], sides=faces[2],
                pixels=pixels, width=4 if pixels else 0, height=4 if pixels else 0)


def synthetic(manifest):
    receipt = dict(run="synthetic", pid=44, connections=[
        dict(run="synthetic", sender=pid, port=5000 + pid) for pid in (51, 52)])
    ceiling, wall = [evidence.rgba(manifest["images"][f"Assets/room/{role}/albedo.png"])
                     for role in ("ceiling", "wall")]
    reports = []
    for stage in range(3):
        items = []
        for key in (10, 20):
            slots = [surface(0, "Floor", (2, 0, 0)),
                     surface(1, "Room Walls" if key == 10 else "Room Walls Copy", (0, 0, 8), wall),
                     surface(2, "Office Ceiling", (0, 2, 0), ceiling if stage else ""),
                     surface(3, "Room Exterior", (2, 2, 8))]
            if stage < 2 or key == 20:
                slots.append(surface(4, "Stair Finish", (6, 2, 20)))
            items.append(item(key, slots))
        items.append(item(30, [surface(0, "Ramp Finish", (0, 2, 6))]))
        if stage < 2:
            items.append(item(12, []))
        reports.append(dict(pid=44, scene="room", peer="one", session="a" if not stage else "b",
                            request=receipt["connections"][min(stage, 1)].copy(), stage=stage,
                            epoch=1 if not stage else 2, sync=1, deletes=int(stage == 2),
                            wall=wall, ceiling=ceiling, items=items, stairFamily=[112, 201],
                            instances=[110, 120, 130] + ([112, 201] if stage < 2 else []),
                            meshes=3 + int(stage == 2), textures=4, materials=7))
    frames = [(bytes(range(192)) * 256, bytes(49152))] * 2
    return receipt, reports, frames


class EvidenceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory(dir=smoke.HERE)
        cls.addClassCleanup(temp.cleanup)
        root = Path(temp.name) / "trial"
        fixture = Path(os.environ.get("ROOM126_TEST_FIXTURE", smoke.FIXTURE))
        cls.enterClassContext(patch.object(smoke, "FIXTURE", fixture))
        smoke.prepare(root)
        smoke.fixture("verify", root / "sender")
        cls.manifest = smoke.read(root / "source/room.json")
        cls.ceiling = root / "source" / smoke.CEILING
        cls.root = root

    def setUp(self):
        self.receipt, self.reports, self.frames = synthetic(self.manifest)

    def check(self):
        return evidence.check(self.manifest, self.receipt, self.reports, self.frames)

    def test_repeated_destination_refused(self):
        data = self.ceiling.read_bytes()
        with self.assertRaises(FileExistsError):
            smoke.prepare(self.root)
        self.assertEqual(data, self.ceiling.read_bytes())

    def test_new_directory_in_existing_unity_project_refused(self):
        trial = self.root / "unity/Assets/trial"
        with self.assertRaises(ValueError):
            smoke.prepare(trial)
        self.assertFalse(trial.exists())

    def test_complete_controls(self):
        self.assertTrue(all(n > 1024 for n in self.check()))
        self.assertEqual(base64.b64decode(self.reports[1]["ceiling"])[:4], bytes([35, 65, 236, 255]))

    def test_stale_or_absent_observation(self):
        for stage, field, value in [(1, "pid", 55), (1, "epoch", 1), (1, "session", "a"),
                                    (2, "scene", "stale"), (2, "peer", "other"),
                                    (2, "sync", 2), (2, "deletes", 0), (2, "meshes", 6),
                                    (2, "textures", 5), (2, "materials", 14)]:
            with self.subTest(field=field), patch.dict(self.reports[stage], {field: value}):
                with self.assertRaises(ValueError):
                    self.check()
        self.reports[1]["request"]["run"] = "stale"
        with self.assertRaises(ValueError):
            self.check()
        self.reports.pop()
        with self.assertRaises(ValueError):
            self.check()

    def test_material_and_geometry_failures(self):
        missing, live, final = [r["items"][0] for r in self.reports]
        for obj, changes in [
            (missing["slots"][2], live["slots"][2]),
            (live["slots"][2], {"pixels": self.reports[1]["wall"]}),
            (live["slots"][2], {"up": 2, "down": 0}),
            (live["slots"][1], {"name": "Room Walls Copy"}),
            (live, {"guid": "a"*32, "owner": "a"*32}),
            (live, {"uv": 0}), (final, {"slots": live["slots"]}),
            (final, {"maxX": 5.75}), (final, {"visible": False}), (final, {"instance": 120})]:
            with self.subTest(keys=changes.keys()), patch.dict(obj, changes):
                with self.assertRaises(ValueError):
                    self.check()

    def test_removed_helpers_and_untouched_room(self):
        last = self.reports[-1]
        last["instances"].append(201)
        with self.assertRaisesRegex(ValueError, "helper"):
            self.check()
        last["instances"].pop()
        last["items"][1]["vertices"] = last["items"][1]["uv"] = 12
        with self.assertRaisesRegex(ValueError, "unrelated"):
            self.check()

    def test_surviving_slot_identity_and_assignment(self):
        slots = self.reports[2]["items"][0]["slots"]
        with patch.dict(slots[1], sides=128), self.assertRaises(ValueError):
            self.check()
        slots[0], slots[1] = slots[1], slots[0]
        slots[0]["index"], slots[1]["index"] = 0, 1
        with self.assertRaises(ValueError):
            self.check()

    def test_distinct_room_instances(self):
        for report in self.reports:
            report["items"][1]["instance"] = report["items"][0]["instance"]
        with self.assertRaises(ValueError):
            self.check()

    def test_missing_message_counts(self):
        for report in self.reports:
            report.update(meshes=0, textures=0, materials=0)
        with self.assertRaises(ValueError):
            self.check()

    def test_surviving_helper_in_final_inventory(self):
        final = self.reports[2]
        final["instances"].append(777)
        final["stairFamily"].append(777)
        with self.assertRaises(ValueError):
            self.check()

    def test_identical_missing_or_changed_images(self):
        actual, flat = self.frames[0]
        for image in (flat, b"", bytes(reversed(actual))):
            self.frames[1] = image, flat
            with self.assertRaises(ValueError):
                self.check()


if __name__ == "__main__":
    unittest.main()
