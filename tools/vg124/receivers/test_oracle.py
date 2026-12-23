# SPDX-License-Identifier: GPL-2.0-or-later
"""Regression checks independent of the producer's generated expectation tables."""
import copy
import math
import unittest

from oracle import expected
from harness import chunks, compare


def seam_fixture():
    return {
        "boxes": [
            {"owner": "10", "part": "1", "bounds": [0, 0, 0, 4, 4, 4]},
            {"owner": "2", "part": "2", "bounds": [4, 1, 0, 8, 4, 4]},
        ],
        "groups": [{"id": "3", "parts": ["1", "2"]}],
        "actors": [{"id": "8", "path": [[-1, 2, 2], [4, 2, 2], [4, 0.5, 2],
                                        [3.75, 1.25, 2], [9, 2, 2]]}],
        "expected": {"events": [], "weights": []},
    }


class OracleTests(unittest.TestCase):
    def test_partial_seam_uses_euclidean_distance_to_exposed_edge(self):
        trace = expected(seam_fixture())
        self.assertEqual(trace["owners"], ["2", "10"])
        self.assertEqual(trace["events"], [[1, "8", "3", "Enter"], [4, "8", "3", "Exit"]])
        self.assertEqual(trace["weights"], [["8", "3", [0, 1, 0, math.hypot(.25, .25), 0]]])
        self.assertEqual(trace["actions"], [])

    def test_overlap_and_enclosed_box_do_not_contribute_internal_faces(self):
        scene = seam_fixture()
        scene["boxes"][1]["bounds"] = [3, 0, 0, 8, 4, 4]
        scene["boxes"].append({"owner": "2", "part": "3", "bounds": [3, 1, 1, 4, 3, 3]})
        scene["groups"][0]["parts"].append("3")
        scene["actors"][0]["path"] = [[3.125, 2, 2], [4, 2, 2], [8, 2, 2]]
        trace = expected(scene)
        self.assertEqual(trace["events"], [[0, "8", "3", "Enter"]])
        self.assertEqual(trace["weights"], [["8", "3", [1, 1, 0]]])

    def test_group_then_actor_order_and_unique_owners(self):
        scene = seam_fixture()
        scene["boxes"][1]["owner"] = "10"
        scene["groups"].insert(0, {"id": "11", "parts": ["2"]})
        scene["actors"].insert(0, {"id": "20", "path": scene["actors"][0]["path"]})
        trace = expected(scene)
        self.assertEqual(trace["owners"], ["10"])
        self.assertEqual(trace["events"][:4],
                         [[1, "8", "3", "Enter"], [1, "20", "3", "Enter"],
                          [1, "8", "11", "Enter"], [1, "20", "11", "Enter"]])
        self.assertEqual([row[:2] for row in trace["weights"]],
                         [["8", "3"], ["8", "11"], ["20", "3"], ["20", "11"]])

    def test_empty_scene(self):
        self.assertEqual(expected(dict(boxes=[], groups=[], actors=[])),
                         dict(owners=[], events=[], weights=[], actions=[]))

    def test_empty_update_retires_group_without_phantom_samples(self):
        scene = dict(name="vacant", boxes=[], groups=[dict(id="1", parts=[])],
                     actors=[dict(id="2", path=[[1, 2, 3]])])
        trace = expected(scene)
        compare(dict(owners=[], events=[], weights=[], actions=[]), trace)
        record, = chunks(scene)
        self.assertEqual((record["index"], record["count"], record["members"]), (0, 1, []))
        stale = dict(trace, events=[[0, "2", "1", "Enter"]])
        with self.assertRaises(ValueError):
            compare(stale, stale)

    def test_invalid_shapes_and_references(self):
        for table, field, value in [
            ("boxes", "owner", "01"), ("boxes", "owner", None),
            ("boxes", "owner", "18446744073709551616"),
            ("boxes", "bounds", [0, 0, 0, 0, 4, 4]),
            ("boxes", "bounds", [0, 0, 0, math.inf, 4, 4]),
            ("groups", "parts", ["1", "1"]), ("groups", "parts", ["3"]),
            ("actors", "path", [[True, 2, 2]]), ("actors", "path", [[0, 2]]),
        ]:
            with self.subTest(table=table, field=field, value=value):
                scene = seam_fixture()
                scene[table][0][field] = value
                with self.assertRaises(ValueError):
                    expected(scene)

    def test_duplicate_ids(self):
        for table in ("boxes", "groups", "actors"):
            with self.subTest(table=table):
                scene = seam_fixture()
                scene[table].append(copy.deepcopy(scene[table][0]))
                with self.assertRaisesRegex(ValueError, "duplicate"):
                    expected(scene)


if __name__ == "__main__":
    unittest.main()
