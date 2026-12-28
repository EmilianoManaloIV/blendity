# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the acceptance gate without generating any live evidence."""
from ast import literal_eval
import json
from math import dist
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest

TOOLS = Path(__file__).resolve().parents[3] / "tools" / "artist126" / "walk"
sys.path.insert(0, str(TOOLS))
import check
from fixture import cases, RECEIVERS

REVISION = "1" * 40
RUN = "isolated-validator-test"
VALUES = {
    "positive integer": 5, "support gap": 0.1, "clearance": 2,
    "timing samples": [50, 60, 70, 9000],
}


def capture_fixture():
    data = check.plan()
    data.update(revision=REVISION, run=RUN, provenance="fixture")
    for entry in data["captures"]:
        receiver, stage = entry["receiver"], entry["stage"]
        entry.update(
            revision=REVISION, run=RUN, provenance="fixture", version="test",
            evidence=f"fixture/{receiver}/{stage}/observations",
            setup_evidence=f"fixture/{receiver}/{stage}/events",
            connected_receivers=list(RECEIVERS) if stage not in ("solo", "clean_import") else [receiver],
            final_inventory_sha256="a" * 64,
        )
        for row in entry["rows"]:
            row["evidence"] = f"fixture/{receiver}/{stage}/{row['id']}"
            for key, value in cases(receiver)[row["id"]].items():
                row[key] = VALUES.get(value, value) if isinstance(value, str) else value
            if "ticks" in row:
                row["ticks"] = 240
    return data


def select(data, case, receiver="unity", stage="solo"):
    entry = next(entry for entry in data["captures"]
                 if (entry["receiver"], entry["stage"]) == (receiver, stage))
    return next(row for row in entry["rows"] if row["id"] == case)


class WalkGateTest(unittest.TestCase):
    def setUp(self):
        self.data = capture_fixture()

    def result(self):
        return check.evaluate(self.data, REVISION, RUN)

    def run_cli(self, content, *args):
        with TemporaryDirectory() as directory:
            path = Path(directory) / "capture.json"
            path.write_text(content, encoding="utf8")
            return subprocess.run([sys.executable, "-B", str(TOOLS / "check.py"),
                                   str(path), *args], capture_output=True, text=True, check=False)

    def test_complete_fixture_reports_cost_and_never_qualifies(self):
        result = self.result()
        self.assertEqual(result["status"], "fixture")
        self.assertEqual(result["issues"], [])
        self.assertEqual(len(result["measurements"]), 306)
        self.assertEqual(
            result["measurements"][0]["physics_step_ns"],
            {"sample_count": 4, "median": 65, "p95": 9000, "worst": 9000},
        )
        cli = self.run_cli(json.dumps(self.data), "--revision", REVISION, "--run", RUN)
        self.assertEqual((cli.returncode, json.loads(cli.stdout)["status"]), (1, "fixture"))

    def test_live_branch_requires_explicit_revision_and_run_pins(self):
        self.data["provenance"] = "live"
        for entry in self.data["captures"]:
            entry["provenance"] = "live"
        result = check.evaluate(self.data)
        self.assertEqual(result["status"], "failed")
        self.assertIn("live captures require --revision and --run", result["issues"])
        self.assertEqual(self.result()["status"], "passed")
        self.assertEqual(check.evaluate(self.data, "2" * 40, "stale")["status"], "failed")

    def test_live_envelope_rejects_a_fixture_capture(self):
        self.data["provenance"] = "live"
        self.assertEqual(self.result()["status"], "failed")

    def test_missing_receiver_stage_duplicate_and_stale_capture_fail(self):
        entries = self.data["captures"]
        entries[1]["run"] = "another run"
        entries[2]["revision"] = "2" * 40
        entries[2]["connected_receivers"] = ["unity"]
        entries[-1] = entries[0]
        issues = self.result()["issues"]
        self.assertIn("unity/solo: duplicate capture", issues)
        self.assertIn("blender/clean_import: missing capture", issues)
        self.assertIn("unity/simultaneous: run differs from the capture envelope", issues)
        self.assertIn("unity/slow: revision differs from the capture envelope", issues)
        self.assertIn("unity/slow: connected_receivers differs from the capture envelope", issues)

    def test_reopen_compares_to_solo_and_requires_provenance(self):
        reopened = next(entry for entry in self.data["captures"] if entry["stage"] == "reopen")
        reopened.update(final_inventory_sha256="b" * 64, setup_evidence=" ")
        issues = self.result()["issues"]
        self.assertIn("unity/reopen: final_inventory_sha256 differs from solo", issues)
        self.assertIn("unity/reopen: missing setup_evidence", issues)

    def test_mixed_cancel_and_removed_components_cannot_change_other_targets(self):
        mixed = select(self.data, "components/new/cancel_mixed")
        mixed["after"] = [1, 1, 1]
        regenerated = select(self.data, "components/upgraded/regenerate_without_collider")
        regenerated["persisted"] = [1, 1, 1]
        regenerated["other_targets_unchanged"] = False
        issues = self.result()["issues"]
        self.assertEqual(len(issues), 3)
        self.assertTrue(any("cancel_mixed: after" in issue for issue in issues))
        self.assertTrue(any("regenerate_without_collider: persisted" in issue for issue in issues))
        self.assertTrue(any("regenerate_without_collider: other_targets_unchanged" in issue
                            for issue in issues))

    def test_positions_accept_rounding_but_reject_wrong_target_on_reopen(self):
        row = select(self.data, "placement/reopen_free", stage="reopen")
        row["receiver_m"] = [1.8705, 0, 1.11]
        self.assertEqual(self.result()["status"], "fixture")
        row["receiver_m"] = [2, 0, 1.11]
        self.assertIn("unity/reopen/placement/reopen_free: receiver_m invalid or differs from fixture",
                      self.result()["issues"])

    def test_draw_piece_needs_findings_separate_from_room(self):
        row = select(self.data, "placement/blockout_wall")
        for field in ("draw_piece_active_mode", "draw_piece_source_m", "draw_piece_receiver_m"):
            del row[field]
        issues = self.result()["issues"]
        self.assertEqual(len(issues), 4)
        for field in ("draw_piece_active_mode", "draw_piece_source_m", "draw_piece_receiver_m"):
            self.assertTrue(any(field in issue for issue in issues))

    def test_draw_piece_mode_and_origins_cannot_disagree_with_fixture(self):
        row = select(self.data, "placement/editor_off")
        row.update(draw_piece_active_mode="free", draw_piece_source_m=[2, 0, 1.11],
                   draw_piece_receiver_m=[2, 0, 1.11])
        self.assertCountEqual(
            self.result()["issues"],
            [f"unity/solo/placement/editor_off: {field} invalid or differs from fixture"
             for field in ("draw_piece_active_mode", "draw_piece_source_m", "draw_piece_receiver_m")],
        )

    def test_documented_snap_inputs_reach_the_intended_targets(self):
        documented = {}
        for line in (TOOLS / "README.md").read_text(encoding="utf-8").splitlines():
            if line.startswith("| "):
                action, raw, _ = (column.strip() for column in line.strip("|").split("|"))
                if raw.startswith("("):
                    documented[action] = literal_eval(raw)
        references = {
            "New default and Blockout wall": ("blockout_wall", 0.08),
            "Blockout corner": ("blockout_corner", 0.08),
            "Blockout opening": ("blockout_opening", 0.08),
            "Blockout floor": ("blockout_floor", 0.08),
            "Blockout rotated/scaled": ("blockout_rotated_scaled", 0.08),
            "Editor grid": ("editor_grid", 0.03),
            "Editor vertex": ("editor_vertex", 0.03),
            "Editor edge": ("editor_edge", 0.03),
            "Editor face": ("editor_face", 0.03),
        }
        for action, (case, reach) in references.items():
            with self.subTest(action=action):
                target = select(self.data, f"placement/{case}")["source_m"]
                offset = dist(documented[action], target)
                self.assertGreater(offset, 0.001)
                self.assertLessEqual(offset, reach)

    def test_player_speed_accepts_float_encoding_and_tick_frequency_stays_integer(self):
        row = select(self.data, "stairs/l_turn/automatic/up")
        original = row["player"]
        row["player"] = {**original, "speed_m_s": 2.0}
        self.assertEqual(self.result()["status"], "fixture")
        for variation in ({"tick_hz": 60.0}, {"speed_m_s": True}):
            row["player"] = {**original, **variation}
            self.assertEqual(self.result()["status"], "failed")

    def test_partial_walk_and_teleport_fail_and_blender_gameplay_cannot_substitute(self):
        select(self.data, "stairs/u_turn/manual/down")["method"] = "teleport"
        select(self.data, "stairs/spiral/automatic/up")["landing_visits"] = 2
        select(self.data, "stairs/straight/manual", receiver="blender")["ticks"] = 50
        issues = self.result()["issues"]
        self.assertTrue(any("manual/down: method" in issue for issue in issues))
        self.assertTrue(any("automatic/up: landing_visits" in issue for issue in issues))
        self.assertTrue(any("blender/solo/stairs/straight/manual: missing or unexpected fields" == issue
                            for issue in issues))

    def test_straight_automatic_descent_cannot_gain_61_parts(self):
        row = select(self.data, "stairs/straight/automatic/down")
        row["owned_count"] = 66
        self.data["captures"].reverse()
        for entry in self.data["captures"]:
            entry["rows"].reverse()
        result = self.result()
        self.assertEqual((result["status"], result["measurements"]), ("failed", []))
        self.assertEqual(result["issues"], [
            "unity/solo/stairs/straight/automatic/down: owned_count 66 differs from "
            "unity/solo/stairs/straight/automatic/up (5)",
        ])

    def test_unchanged_fit_counts_survive_every_stage_including_metadata(self):
        for entry in self.data["captures"]:
            case = "stairs/u_turn/manual"
            if entry["receiver"] != "blender":
                case += "/down"
            with self.subTest(receiver=entry["receiver"], stage=entry["stage"]):
                row = select(self.data, case, entry["receiver"], entry["stage"])
                row["owned_count"] = 9
                self.assertEqual(self.result()["status"], "failed")
                row["owned_count"] = 5

    def test_both_directions_changing_together_still_fail_after_reconnect(self):
        for direction in ("up", "down"):
            select(self.data, f"stairs/l_turn/automatic/{direction}", "godot", "reconnect")["owned_count"] = 6
        self.assertEqual(self.result()["status"], "failed")

    def test_distinct_fits_routes_and_receivers_can_have_distinct_counts(self):
        for entry in self.data["captures"]:
            for row in entry["rows"]:
                if not row["id"].startswith("stairs/"):
                    continue
                _, stair, fit, *_ = row["id"].split("/")
                row["owned_count"] = (5 + RECEIVERS.index(entry["receiver"])
                                      + 4 * (stair == "spiral") + 8 * (fit == "manual"))
        self.assertEqual(self.result()["status"], "fixture")

    def test_controller_walks_need_enough_ticks_for_each_flight(self):
        for stair, minimum in (("straight", 81), ("l_turn", 72), ("u_turn", 72), ("spiral", 191)):
            with self.subTest(stair=stair):
                up = select(self.data, f"stairs/{stair}/automatic/up")
                down = select(self.data, f"stairs/{stair}/automatic/down")
                up["ticks"] = minimum
                down["ticks"] = minimum + 1
                self.assertEqual(self.result()["status"], "fixture")
                for invalid in (1, minimum - 1):
                    down["ticks"] = invalid
                    self.assertEqual(self.result()["issues"], [
                        f"unity/solo/stairs/{stair}/automatic/down: ticks below minimum {minimum}",
                    ])
                down["ticks"] = minimum + 1

    def test_missing_or_malformed_walk_counts_and_ticks_fail_cleanly(self):
        row = select(self.data, "stairs/straight/manual/up")
        for field in ("owned_count", "ticks"):
            with self.subTest(field=field):
                original = row.pop(field)
                self.assertEqual(self.result()["status"], "failed")
                for value in (None, True, 5.0, [], {}, 2**64):
                    row[field] = value
                    self.assertEqual(self.result()["status"], "failed")
                row[field] = original
        metadata = select(self.data, "stairs/straight/manual", "blender")
        del metadata["owned_count"]
        self.assertEqual(self.result()["status"], "failed")

    def test_stair_clearance_and_compound_shape_count_fail_independently(self):
        stairs = select(self.data, "stairs/l_turn/automatic/up")
        stairs["overhead_clearance_m"] = 1.6
        stairs["support_gap_m"] = 0.25
        select(self.data, "architecture/compound_65")["owned_count"] = 64
        self.assertEqual(len(self.result()["issues"]), 3)

    def test_disabled_component_cannot_leave_one_live_shape(self):
        row = select(self.data, "lifecycle/adaptive/disable")
        row["receiver_first_sync"] = 1
        self.assertIn("unity/solo/lifecycle/adaptive/disable: receiver_first_sync invalid or differs from fixture",
                      self.result()["issues"])

    def test_invalid_numeric_values_fail(self):
        row = select(self.data, "stairs/straight/automatic/up")
        row.update(ticks=True, support_gap_m=float("nan"), overhead_clearance_m=float("inf"),
                   physics_step_ns=[100, 200, 2**100, 400])
        self.assertEqual(len(self.result()["issues"]), 4)
        self.assertEqual(self.result()["measurements"], [])

    def test_missing_duplicate_and_blank_evidence_rows_fail(self):
        rows = self.data["captures"][0]["rows"]
        missing = rows.pop()
        rows[0]["evidence"] = " "
        rows.append(dict(rows[1]))
        issues = self.result()["issues"]
        self.assertIn(f"unity/solo/{missing['id']}: missing case", issues)
        self.assertIn(f"unity/solo/{rows[0]['id']}: missing evidence reference", issues)
        self.assertIn(f"unity/solo/{rows[1]['id']}: duplicate or unknown case", issues)

    def test_cli_rejects_malformed_and_ambiguous_json(self):
        for bad_json in ('{', '{"run": 1, "run": 2}', '{"value": NaN}'):
            with self.subTest(bad_json=bad_json):
                cli = self.run_cli(bad_json)
                self.assertEqual((cli.returncode, json.loads(cli.stdout)["status"]), (1, "failed"))
                self.assertEqual(cli.stderr, "")

    def test_plan_lists_every_context_without_observed_values(self):
        data = check.plan()
        captures = data["captures"]
        self.assertEqual(len(captures), 24)
        self.assertEqual(sum(len(entry["rows"]) for entry in captures), 1488)
        self.assertIsNone(data["provenance"])
        for entry in captures:
            self.assertIsNone(entry["connected_receivers"])
            for row in entry["rows"]:
                self.assertTrue(all(value is None for key, value in row.items() if key != "id"))


if __name__ == "__main__":
    unittest.main()
