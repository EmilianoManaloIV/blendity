"""Synthetic acceptance checks for the offline trace validator."""
import json
import tempfile
import unittest
from pathlib import Path

import check


def trace(peer="unity1"):
    # JSON round trip separates repeated packets as in a capture.
    return json.loads(json.dumps(dict(peer=peer, cases=check.scenarios(peer))))


class Acceptance(unittest.TestCase):
    def test_four_peers(self):
        for peer in ("unity1", "ue1", "godot1", "blender1"):
            with self.subTest(peer=peer):
                observed = trace(peer)
                check.check(observed)
                race = observed["cases"]["alternate"]
                self.assertEqual([s["revision"] for s in race], [8, 8, 9, 10, 11, 11, 12])
                self.assertEqual([s["source"] for s in race],
                                 [[1, 2], [1, 2], [0, 0], [3, 0], [5, 0], [5, 0], [3, 0]])
                self.assertEqual(race[0]["packet"]["origin"], peer)
                self.assertNotEqual(race[1]["packet"]["origin"], peer)
                self.assertEqual(race[1]["packet"]["changes"][0]["base"], "7")
                independent = observed["cases"]["independent"][-1]
                self.assertEqual(independent["source"], [3, 2])
                self.assertEqual(independent["packet"]["changes"][0]["base"], "7")

    def test_reject_corruption(self):
        for case, index, key, value in (
            ("alternate", 1, "writes", 1),
            ("alternate", 2, "source", [0, 2]),
            ("alternate", 3, "echoes", 1),
            ("alternate", 5, "result", "applied"),
            ("alternate", 6, "revision", 10),
            ("independent", 1, "source", [0, 2]),
            ("recovery", 1, "source", [0, 0]),
            ("recovery", 2, "writes", 2),
            ("recovery", 2, "revision", 9),
            ("decline", 0, "writes", False),
            ("legacy", 0, "packet", {}),
        ):
            with self.subTest(case=case, index=index, key=key):
                observed = trace()
                observed["cases"][case][index][key] = value
                with self.assertRaises(ValueError):
                    check.check(observed)

    def test_protected_data(self):
        for case in ("locked", "keyframe", "deleted_parent", "decline", "local_override",
                     "unsupported_topology", "legacy", "stop"):
            with self.subTest(case=case):
                observed = trace()
                event = observed["cases"][case][0]
                self.assertEqual(event["writes"], 0)
                event["unexpected_changes"] = ["destination/unrelated"]
                with self.assertRaises(ValueError):
                    check.check(observed)

    def test_retry_identity_and_completeness(self):
        observed = trace()
        steps = observed["cases"]["recovery"]
        self.assertEqual(steps[0]["packet"], steps[2]["packet"])
        steps[2]["packet"]["sequence"] = "10"
        with self.assertRaises(ValueError):
            check.check(observed)
        steps.pop()
        with self.assertRaises(ValueError):
            check.check(observed)
        with self.assertRaises(ValueError):
            json.loads('{"writes":2,"writes":0}', object_pairs_hook=check.unique)

    def test_export_is_incomplete_and_non_overwriting(self):
        with tempfile.TemporaryDirectory(dir=Path(__file__).parent) as tmp:
            target = Path(tmp) / "fixtures"
            check.export(target)
            for peer in check.PEERS:
                blank = json.loads((target / f"{peer}.json").read_text(encoding="utf-8"))
                with self.assertRaises(ValueError):
                    check.check(blank)
                lines = (target / f"{peer}.jsonl").read_text(encoding="utf-8").splitlines()
                packets = [json.loads(line) for line in lines]
                self.assertEqual(packets, [s["packet"] for steps in blank["cases"].values()
                                           for s in steps if s["packet"]])
                self.assertEqual(packets[0]["changes"][0], {
                    "target": "v1/house/room/i1/wall", "field": "transform", "base": "7",
                    "value": "[1,0,0,0,0,0,1,1,1,1]"})
            with self.assertRaises(FileExistsError):
                check.export(target)
