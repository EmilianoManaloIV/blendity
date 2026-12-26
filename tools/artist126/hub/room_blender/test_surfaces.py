# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline diagnostics and rejection controls only."""

import json
from types import SimpleNamespace as Record
import unittest

import checks


class SurfaceDiagnostics(unittest.TestCase):
    def test_active_faces_distinguish_sender_from_native_override(self):
        mat = Record(name="Office Ceiling.001", get={"blendity_key": 72}.get)
        mesh = Record(polygons=[Record(material_index=2) for _ in range(2)])
        obj = Record(type="MESH", data=mesh,
                     material_slots=[None, None, Record(material=mat, link="OBJECT")])
        receiver = Record(objects={10: obj}, slots={10: [51, 52, 53]},
                          material_msgs={53: dict(name="office-ceiling", maps={"Base_Map": 8})})
        logged = json.loads(json.dumps(checks.active_slots(receiver, 10)))
        self.assertEqual(logged, [dict(index=2, faces=2, sender_key=53, sender="office-ceiling",
                                      native_key=72, native="Office Ceiling.001", link="OBJECT",
                                      requested=["Base_Map"])])

    def test_partial_sync_keeps_empty_and_out_of_range_assignments_visible(self):
        mesh = Record(polygons=[Record(material_index=i) for i in (3, 0, 1)])
        obj = Record(type="MESH", data=mesh, material_slots=[Record(material=None, link="DATA")])
        receiver = Record(objects={10: obj}, slots={10: [51, 52]},
                          material_msgs={52: dict(name="Room Walls")})
        rows = checks.active_slots(receiver, 10)
        self.assertEqual([(r["index"], r["link"], r["sender_key"], r["sender"]) for r in rows],
                         [(0, "DATA", 51, None), (1, None, 52, "Room Walls"), (3, None, None, None)])
        for row in rows:
            self.assertIsNone(row["native"])
            self.assertIsNone(row["native_key"])
        self.assertEqual(checks.active_slots(receiver, 20), {"error": "missing mesh"})

    def test_alias_suffix_and_swapped_wall_are_rejected_with_expected_and_actual_names(self):
        names = {"Room Exterior", "Office Ceiling", "Room Walls", "Floor", "Stair Finish"}
        for original, wrong in (("Office Ceiling", "office-ceiling"),
                                ("Office Ceiling", "Office Ceiling.001"),
                                ("Room Walls", "Room Walls Copy")):
            slots = dict.fromkeys((names - {original}) | {wrong})
            item = dict(binding="room", owner="room", left=-5.75, right=4.25, slots=slots)
            with self.subTest(wrong=wrong):
                with self.assertRaisesRegex(ValueError, "10 wrong surfaces") as failure:
                    checks.check_mesh(item, "10", 0, {})
                expected, actual = str(failure.exception).split(", got ")
                self.assertIn(repr(original), expected)
                self.assertIn(repr(wrong), actual)
