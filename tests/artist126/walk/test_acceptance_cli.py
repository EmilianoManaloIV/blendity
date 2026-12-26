# SPDX-License-Identifier: GPL-2.0-or-later
"""Independent command-line acceptance tests for the 1248 validator."""
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest

from test_check import REVISION, RUN, TOOLS, capture_fixture, select


class WalkAcceptanceCliTest(unittest.TestCase):
    def run_capture(self, data):
        with TemporaryDirectory() as directory:
            path = Path(directory) / "capture.json"
            path.write_text(json.dumps(data), encoding="utf-8")
            cli = subprocess.run(
                [sys.executable, "-B", str(TOOLS / "check.py"), str(path),
                 "--revision", REVISION, "--run", RUN],
                capture_output=True, text=True, check=False,
            )
        self.assertEqual(cli.stderr, "")
        return cli.returncode, json.loads(cli.stdout)

    def test_plan_exposes_all_receiver_stages_and_shape_retirement_paths(self):
        cli = subprocess.run(
            [sys.executable, "-B", str(TOOLS / "check.py"), "--plan"],
            capture_output=True, text=True, check=True,
        )
        self.assertEqual(cli.stderr, "")
        data = json.loads(cli.stdout)
        receivers = {"unity", "unreal", "godot", "blender"}
        stages = {"solo", "simultaneous", "slow", "reconnect", "reopen", "clean_import"}
        contexts = [(entry["receiver"], entry["stage"]) for entry in data["captures"]]
        self.assertCountEqual(contexts, [(receiver, stage) for receiver in receivers for stage in stages])
        for entry in data["captures"]:
            with self.subTest(receiver=entry["receiver"], stage=entry["stage"]):
                rows = {row["id"]: row for row in entry["rows"]}
                for scene in ("new", "upgraded"):
                    self.assertIn(f"components/{scene}/apply_mixed_incompatible", rows)
                for mode in ("adaptive", "continuous", "manual"):
                    for action in ("disable", "remove", "delete"):
                        self.assertIn("receiver_first_sync", rows[f"lifecycle/{mode}/{action}"])
                for route in ("straight", "l_turn", "u_turn", "spiral"):
                    for fit in ("automatic", "manual"):
                        prefix = f"stairs/{route}/{fit}"
                        if entry["receiver"] == "blender":
                            self.assertNotIn("physics_step_ns", rows[prefix])
                        else:
                            for direction in ("up", "down"):
                                self.assertIn("physics_step_ns", rows[f"{prefix}/{direction}"])
                compound = rows["architecture/compound_65"]
                self.assertIsNone(compound["owned_count"])
                self.assertIsNone(compound["evidence"])

    def test_wrong_undo_snap_player_and_reconnect_inventory_fail_together(self):
        data = capture_fixture()
        select(data, "components/upgraded/apply_mixed_incompatible", "godot", "clean_import").update(
            applied_targets=["door", "incompatible_light"], final=[1, 1, 1],
        )
        select(data, "placement/blockout_corner", "unreal", "reopen")["receiver_m"] = [2, 0, 1.87]
        player = select(data, "stairs/spiral/manual/down", "godot", "simultaneous")["player"]
        select(data, "stairs/spiral/manual/down", "godot", "simultaneous")["player"] = {
            **player, "radius_m": 0.15,
        }
        select(data, "lifecycle/manual/delete", "unity", "reconnect")["receiver_first_sync"] = 1
        exit_code, result = self.run_capture(data)
        self.assertEqual((exit_code, result["status"], result["measurements"]), (1, "failed", []))
        expected = [
            ("godot/clean_import/components/upgraded/apply_mixed_incompatible", "applied_targets"),
            ("godot/clean_import/components/upgraded/apply_mixed_incompatible", "final"),
            ("unreal/reopen/placement/blockout_corner", "receiver_m"),
            ("godot/simultaneous/stairs/spiral/manual/down", "player"),
            ("unity/reconnect/lifecycle/manual/delete", "receiver_first_sync"),
        ]
        self.assertCountEqual(
            result["issues"],
            [f"{case}: {field} invalid or differs from fixture" for case, field in expected],
        )

    def test_compound_cost_uses_nearest_rank_percentile_and_keeps_the_worst(self):
        data = capture_fixture()
        compound = select(data, "architecture/compound_65", "unreal", "slow")
        compound["physics_step_ns"] = [900, *range(20, 0, -1)]
        exit_code, result = self.run_capture(data)
        self.assertEqual((exit_code, result["status"]), (1, "fixture"))
        self.assertEqual(result["issues"], [])
        measure = next(
            row for row in result["measurements"]
            if (row["receiver"], row["stage"], row["case"])
            == ("unreal", "slow", "architecture/compound_65")
        )
        self.assertEqual(measure["owned_count"], 65)
        self.assertEqual(
            measure["physics_step_ns"],
            {"sample_count": 21, "median": 11, "p95": 20, "worst": 900},
        )

    def test_accepted_timing_samples_do_not_report_a_median_below_every_sample(self):
        data = capture_fixture()
        samples = [2**53 + 1] * 4
        select(data, "architecture/compound_65")["physics_step_ns"] = samples
        exit_code, result = self.run_capture(data)
        self.assertEqual(exit_code, 1)
        if result["status"] == "failed":
            self.assertEqual(
                result["issues"],
                ["unity/solo/architecture/compound_65: physics_step_ns invalid or differs from fixture"],
            )
            self.assertEqual(result["measurements"], [])
        else:
            self.assertEqual(result["status"], "fixture")
            measure = next(
                row for row in result["measurements"]
                if (row["receiver"], row["stage"], row["case"])
                == ("unity", "solo", "architecture/compound_65")
            )
            self.assertEqual(measure["physics_step_ns"]["median"], samples[0])
