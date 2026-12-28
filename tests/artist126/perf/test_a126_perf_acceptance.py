# SPDX-License-Identifier: GPL-2.0-or-later
"""Independent acceptance cases for task 1250. Times and assets are fixtures."""

from itertools import product
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from test_a126_perf_report import MS, TOOLS, cell, make_capture, manifest
from a126_perf_plan import PROFILES
from a126_perf_report import report
from a126_perf_trace import validate_event


RECEIVERS = ("unity", "unreal", "godot", "blender")
UINT64_MAX = (1 << 64) - 1
REPORT_COMMAND = [sys.executable, "-B", str(TOOLS / "a126_perf_report.py")]


def edit_stage(events, kind, stage):
    return next(event for event in events if event["kind"] == kind and event["stage"] == stage)


class PerfAcceptanceTest(unittest.TestCase):
    def test_cli_reports_every_planned_cell_and_keeps_fixture_out_of_live_coverage(self):
        plan = subprocess.run([*REPORT_COMMAND, "--plan"], check=True, capture_output=True, text=True)
        planned = json.loads(plan.stdout)["cells"]
        topologies = [(peer, slow) for peer in RECEIVERS for slow in (None, peer)]
        topologies += [("all", slow) for slow in (None, *RECEIVERS)]
        expected = {
            (profile, tier, cache, workload, topology, slow)
            for profile, tier, cache, workload, (topology, slow) in product(
                ("balanced", "maximum", "efficient", "custom"), ("lower", "higher"),
                ("cold", "warm"), ("empty", "room", "architecture", "upload", "interrupted"),
                topologies,
            )
        }
        keys = ("profile", "tier", "cache", "workload", "topology", "slow")
        self.assertEqual(len(planned), len(expected))
        self.assertEqual({tuple(row[key] for key in keys) for row in planned}, expected)

        with tempfile.TemporaryDirectory(dir=Path(__file__).parent) as scratch:
            run_path = Path(scratch) / "runs.json"
            event_path = Path(scratch) / "capture.jsonl"
            rows = {}
            with event_path.open("w", encoding="utf-8") as stream:
                for run, settings in enumerate(planned, start=1):
                    row, events = make_capture(settings, run)
                    rows[str(run)] = row
                    for event in events:
                        stream.write(json.dumps(event) + "\n")
            run_path.write_text(json.dumps(dict(v=1, runs=rows)), encoding="utf-8")
            result = subprocess.run([*REPORT_COMMAND, "--require-live", str(run_path), str(event_path)],
                                    capture_output=True, text=True)
        self.assertEqual(result.returncode, 1, result.stderr)
        summary = json.loads(result.stdout)
        self.assertEqual(summary["required_cells"], len(expected))
        self.assertEqual(summary["matched_live_cells"], 0)
        self.assertEqual(len(summary["runs"]), len(expected))
        self.assertTrue(all(run["verified"] and run["evidence"] == "fixture" for run in summary["runs"]))
        self.assertEqual(len(summary["missing_cells"]), len(expected))

    def test_slow_complex_preview_can_apply_and_render_after_release(self):
        row, events = make_capture(cell(workload="architecture", slow="unity"))
        release = edit_stage(events, "complex", "release")["ns"]
        edit_stage(events, "complex", "preview_applied")["ns"] = release + MS
        edit_stage(events, "complex", "preview_rendered")["ns"] = release + 2 * MS
        run = report(manifest(row), events)["runs"][0]
        destination = run["destinations"]["unity"]
        self.assertTrue(run["verified"], destination["issues"])
        self.assertEqual(destination["latency"]["complex_preview"]["median_ns"], 255 * MS)
        self.assertEqual(destination["latency"]["complex_final"]["median_ns"], 209 * MS)

    def test_preview_must_render_strictly_before_final_apply(self):
        row, events = make_capture(cell(workload="architecture"))
        edit_stage(events, "complex", "preview_rendered")["ns"] = edit_stage(
            events, "complex", "applied")["ns"]
        run = report(manifest(row), events)["runs"][0]
        self.assertFalse(run["verified"])
        self.assertEqual(run["evidence"], "partial")
        self.assertTrue(run["destinations"]["unity"]["issues"])

    def test_uint64_trace_counters_accept_upper_bound_and_reject_overflow(self):
        transfer = dict(v=1, run=UINT64_MAX, epoch=UINT64_MAX, object=UINT64_MAX,
                        edit=UINT64_MAX, revision=UINT64_MAX, kind="mesh", stage="transfer",
                        destination="unity", ns=UINT64_MAX, bytes=UINT64_MAX)
        validate_event(transfer, RECEIVERS)
        for field in ("run", "epoch", "object", "edit", "revision", "ns", "bytes"):
            with self.subTest(field=field):
                with self.assertRaises(ValueError):
                    validate_event({**transfer, field: UINT64_MAX + 1}, RECEIVERS)

    def test_reconnect_keeps_newest_revision_for_same_object(self):
        row, events = make_capture(cell(workload="architecture"))
        row["edits"]["complex"] = [1, 2]
        row["final"]["unity"] = [dict(row["final"]["unity"][-1], object=1)]
        for event in events:
            if event["kind"] == "complex":
                event.update(object=1, edit=2, epoch=2)
        verified = report(manifest(row), events)["runs"][0]
        self.assertTrue(verified["verified"], verified["destinations"]["unity"]["issues"])
        self.assertEqual(verified["destinations"]["unity"]["observed_final"][0]["revision"], 9)

        for event in events:
            if event["kind"] == "complex":
                event["revision"] = 8
        row["final"]["unity"][0]["revision"] = 8
        stale = report(manifest(row), events)["runs"][0]
        self.assertFalse(stale["verified"])
        self.assertIn("stale final for object 1", stale["destinations"]["unity"]["issues"])

    def test_reconnect_during_upload_excludes_only_stale_run_from_comparisons(self):
        rows, events = {}, []
        for run, profile in enumerate(PROFILES, 1):
            row, capture = make_capture(cell(workload="interrupted", topology="all", profile=profile),
                                        run, evidence="live")
            rows[str(run)] = row
            for event in capture:
                if run == 1 and event["destination"] == "unity" and event["kind"] == "transform":
                    event["epoch"] = 2
            events.extend(capture)
        summary = report(dict(v=1, runs=rows), reversed(events))
        stale, *controls = summary["runs"]
        self.assertEqual(stale["evidence"], "partial")
        self.assertIn("stale receiver epoch", stale["destinations"]["unity"]["issues"])
        self.assertFalse(any(stale["destinations"][peer]["issues"] for peer in RECEIVERS[1:]))
        self.assertTrue(all(run["verified"] for run in controls))
        self.assertEqual(summary["matched_live_cells"], 0)
        self.assertEqual(summary["comparisons"][0]["missing_profiles"], [PROFILES[0]])

    def test_epoch_tie_allows_reconnect_but_late_old_frame_does_not(self):
        row, events = make_capture(cell(workload="architecture"))
        for event in events:
            if event["kind"] == "complex":
                event["epoch"] = 2
        frame = edit_stage(events, "transform", "rendered")
        frame["ns"] = edit_stage(events, "complex", "input")["ns"]
        row["final"]["unity"][0]["ns"] = frame["ns"] + MS
        self.assertTrue(report(manifest(row), reversed(events))["runs"][0]["verified"])
        frame["ns"] += MS
        run = report(manifest(row), reversed(events))["runs"][0]
        self.assertFalse(run["verified"])
        self.assertIn("stale receiver epoch", run["destinations"]["unity"]["issues"])

    def test_incomplete_edit_still_exposes_old_epoch_callbacks(self):
        row, events = make_capture(cell(workload="architecture"))
        for event in events:
            if event["kind"] == "transform":
                event["epoch"] = 2
        events.remove(edit_stage(events, "complex", "rendered"))
        run = report(manifest(row), reversed(events))["runs"][0]
        issues = run["destinations"]["unity"]["issues"]
        self.assertFalse(run["verified"])
        self.assertIn("stale receiver epoch", issues)
        self.assertIn("complex: missing stages: rendered", issues)

    def test_every_lone_callback_after_reconnect_flags_the_old_epoch(self):
        row, events = make_capture(cell(workload="architecture"))
        current = [dict(event, epoch=2) for event in events if event["kind"] == "transform"]
        for callback in events:
            if callback["kind"] != "complex":
                continue
            with self.subTest(stage=callback["stage"]):
                # The only old observation falls between two new ones.
                old = dict(callback, ns=current[0]["ns"] + 1)
                run = report(manifest(row), [*reversed(current), old])["runs"][0]
                self.assertEqual(run["evidence"], "partial")
                self.assertIn("stale receiver epoch", run["destinations"]["unity"]["issues"])

    def test_both_clis_reject_stale_epochs_and_advanced_texture_with_matching_readback(self):
        trace = [sys.executable, "-B", str(TOOLS.parent / "metrics" / "a126_baseline_trace.py")]
        with tempfile.TemporaryDirectory(dir=Path(__file__).parent) as scratch:
            runs = Path(scratch) / "runs.json"
            capture = Path(scratch) / "trace.jsonl"
            for case in ("control", "epoch-regression", "texture-advance"):
                with self.subTest(case=case):
                    row, events = make_capture(cell(workload="interrupted", topology="all", slow="godot"))
                    if case == "epoch-regression":
                        for event in events:
                            if event["destination"] == "unity" and event["kind"] == "transform":
                                event["epoch"] = 2
                    if case == "texture-advance":
                        for event in events:
                            if event["kind"] == "texture" and event["stage"] in ("transfer", "applied", "rendered"):
                                event["revision"] = 9
                        for peer in RECEIVERS:
                            row["final"][peer][0]["revision"] = 9
                    runs.write_text(json.dumps(manifest(row)), encoding="utf-8")
                    capture.write_text("".join(json.dumps(event) + "\n" for event in reversed(events)),
                                       encoding="utf-8")
                    baseline = subprocess.run([*trace, str(capture)], capture_output=True, text=True)
                    perf = subprocess.run([*REPORT_COMMAND, str(runs), str(capture)],
                                          capture_output=True, text=True)
                    expected = int(case != "control")
                    self.assertEqual(baseline.returncode, expected, baseline.stderr)
                    self.assertEqual(perf.returncode, expected, perf.stderr)
                    run = json.loads(perf.stdout)["runs"][0]
                    self.assertEqual(run["evidence"], "fixture" if not expected else "partial")
                    if case == "epoch-regression":
                        self.assertIn("stale receiver epoch", baseline.stderr)
                        self.assertIn("stale receiver epoch", run["destinations"]["unity"]["issues"])
                    if case == "texture-advance":
                        self.assertIn("invalid final revision", baseline.stderr)
                        for peer in RECEIVERS:
                            self.assertIn("upload: unexpected release or revision change",
                                          run["destinations"][peer]["issues"])

    def test_slow_receiver_applies_previews_through_the_same_delayed_path(self):
        row, events = make_capture(cell(workload="architecture", slow="unity"))
        transfer = edit_stage(events, "complex", "preview_transfer")["ns"]
        edit_stage(events, "complex", "preview_applied")["ns"] = transfer + MS
        edit_stage(events, "complex", "preview_rendered")["ns"] = transfer + 2 * MS
        run = report(manifest(row), events)["runs"][0]
        self.assertFalse(run["verified"])
        self.assertTrue(run["destinations"]["unity"]["issues"])


if __name__ == "__main__":
    unittest.main()
