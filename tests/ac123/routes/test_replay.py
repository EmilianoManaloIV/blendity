# SPDX-License-Identifier: GPL-2.0-or-later
"""Synthetic evidence only. Run with py -3 -B tests/ac123/routes/test_replay.py."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools" / "ac123"))
import replay

REV = "1" * 40
CASES = {"building": {"paths": [{"state": "clear"}, {"state": "blocked"}]},
         "building-p10": {"paths": [{"state": "blocked"}, {"state": "blocked"}]},
         "building-wide": {"paths": [{"state": "clear"}, {"state": "blocked"}]}}
for case in CASES.values():
    case.update(voids=[[0, 900, 0]], solids=[[900, 900, 0]])
RUNTIMES = ("local", "jolt", "unity", "godot", "unreal", "blender")


def capture(runtime):
    # Repeated digits and small integers stand in for digests only in these tests.
    row = dict(revision=REV, version="mock", log="synthetic.log",
               probes={"building": "011", "building-p10": "011", "building-wide": "010"},
               door_present=dict(initial=True, edited=True, reopened=True, modified=True,
                                 removed=False, reconnected=False),
               snapshots=dict(initial="1"*64, edited="2"*64, reopened="2"*64,
                              modified="3"*64, removed="4"*64, reconnected="4"*64,
                              non_door_before="6"*64, non_door_after="6"*64,
                              manual_before="5"*64, manual_after="5"*64))
    if runtime == "local":
        row["snapshots"]["export"] = "2"*64
        row["doors"] = ["blocked", "caution", "clear"] * 2
        row["routes"] = {"building": ["clear", "blocked"], "building-p10": ["blocked", "blocked"],
                         "building-wide": ["clear", "blocked"]}
        row["instances"] = {step: [f"{i:064x}" for i in range(100)]
                            for step in ("cold", "cached", "cancelled", "edited", "undo", "reopened")}
        for step in ("edited", "reopened"):
            row["instances"][step][37] = "f"*64
    elif runtime != "blender":
        # The uninflated player fits the padded door despite violating the reserve.
        row["player"] = {"building": "reached", "building-p10": "reached",
                         "building-wide": "reached", "table": "blocked"}
        row["triggers"] = ["enter", "exit"]
    return row


class Replay(unittest.TestCase):
    def setUp(self):
        self.rows = {name: capture(name) for name in RUNTIMES}

    def status(self, name, expected):
        report = replay.evaluate(REV, CASES, self.rows)
        self.assertEqual(report["revision"], REV)
        result = report["results"][name]
        self.assertEqual(result["status"], expected, result)
        if expected != "pass":
            self.assertTrue(result["issues"])

    def test_complete_with_metadata_only_blender(self):
        for name in RUNTIMES:
            with self.subTest(runtime=name):
                self.status(name, "pass")

    def test_reserve_and_clearance(self):
        for index in range(6):
            with self.subTest(door=index):
                self.rows["local"] = capture("local")
                self.rows["local"]["doors"][index] = "clear" if index % 3 != 2 else "caution"
                self.status("local", "fail")
        self.rows["local"] = capture("local")
        self.rows["local"]["routes"]["building-p10"][0] = "clear"
        self.status("local", "fail")

    def test_play_is_independent_of_predictions(self):
        self.rows["jolt"]["player"]["building-p10"] = "blocked"
        self.rows["unity"]["player"]["table"] = "reached"
        self.rows["godot"]["triggers"] = ["exit", "enter"]
        self.rows["unreal"]["triggers"] = ["enter"]
        for name in ("jolt", "unity", "godot", "unreal"):
            with self.subTest(runtime=name):
                self.status(name, "fail")

    def test_receiver_may_be_internally_consistent_but_stale(self):
        self.rows["blender"]["snapshots"].update(removed="6"*64, reconnected="6"*64)
        self.status("blender", "fail")

    def test_lifecycle(self):
        for name, key, stale in (("local", "export", "initial"), ("local", "reopened", "initial"),
                                 ("local", "edited", "initial"), ("unity", "manual_after", "edited"),
                                 ("godot", "modified", "edited"), ("unreal", "removed", "modified"),
                                 ("blender", "reconnected", "modified")):
            with self.subTest(runtime=name, step=key):
                self.rows[name] = capture(name)
                snapshots = self.rows[name]["snapshots"]
                snapshots[key] = snapshots[stale]
                self.status(name, "fail")

    def test_void_solid_and_widening_probes(self):
        for name in RUNTIMES:
            for case, wrong in (("building", "111"), ("building-p10", "001"),
                                ("building-p10", "010"), ("building-wide", "011")):
                with self.subTest(runtime=name, case=case, wrong=wrong):
                    self.rows[name] = capture(name)
                    self.rows[name]["probes"][case] = wrong
                    self.status(name, "fail")
            with self.subTest(runtime=name, missing=True):
                self.rows[name] = capture(name)
                del self.rows[name]["probes"]
                self.status(name, "unverified")
            self.rows[name] = capture(name)

    def test_missing_evidence_does_not_hide_mismatches(self):
        snapshots = self.rows["local"]["snapshots"]
        del snapshots["manual_after"]
        snapshots["reopened"] = "9"*64
        with self.subTest(field="reopened"):
            self.status("local", "fail")

        self.rows["local"] = capture("local")
        del self.rows["unity"]["player"]
        self.rows["unity"]["triggers"] = []
        with self.subTest(field="triggers"):
            self.status("unity", "fail")

        del self.rows["godot"]["player"]["table"]
        with self.subTest(field="table"):
            self.status("godot", "unverified")

        batch = self.rows["local"]["instances"]
        del batch["cached"]
        batch["edited"][38] = batch["reopened"][38] = "a"*64
        with self.subTest(field="edited"):
            self.status("local", "fail")

    def test_remove_only_door_owner(self):
        for name in RUNTIMES:
            for step in ("removed", "reconnected"):
                with self.subTest(runtime=name, step=step):
                    self.rows[name] = capture(name)
                    self.rows[name]["door_present"][step] = True
                    self.status(name, "fail")
            with self.subTest(runtime=name, collateral=True):
                self.rows[name] = capture(name)
                self.rows[name]["snapshots"]["non_door_after"] = "7"*64
                self.status(name, "fail")
            self.rows[name] = capture(name)

    def test_batch(self):
        for step in ("cached", "cancelled", "edited", "undo", "reopened"):
            with self.subTest(step=step):
                self.rows["local"] = capture("local")
                self.rows["local"]["instances"][step][38] = "a"*64
                self.status("local", "fail")
        self.rows["local"] = capture("local")
        batch = self.rows["local"]["instances"]
        batch["edited"] = batch["reopened"] = batch["cold"][:]
        self.status("local", "fail")

    def test_stale_reference_cannot_verify_receivers(self):
        self.rows["local"]["revision"] = "2"*40
        self.status("local", "fail")
        for name in RUNTIMES[1:]:
            with self.subTest(runtime=name):
                report = replay.evaluate(REV, CASES, self.rows)
                self.assertNotEqual(report["results"][name]["status"], "pass")

    def test_missing_and_wrong_revision(self):
        del self.rows["jolt"]
        del self.rows["godot"]["triggers"]
        del self.rows["unity"]["snapshots"]["reconnected"]
        self.rows["unreal"]["revision"] = "2"*40
        for name in ("jolt", "godot", "unity"):
            with self.subTest(runtime=name):
                self.status(name, "unverified")
        self.status("unreal", "fail")


if __name__ == "__main__":
    unittest.main()
