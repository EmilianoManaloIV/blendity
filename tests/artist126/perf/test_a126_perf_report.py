# SPDX-License-Identifier: GPL-2.0-or-later
"""Fixture-driven checks for the offline report. Numbers here are synthetic."""

from copy import deepcopy
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

TOOLS = Path(__file__).resolve().parents[3] / "tools" / "artist126" / "perf"
sys.path.insert(0, str(TOOLS))
from a126_perf_plan import MIN_UPLOAD_BYTES, SLOW_INTERVAL_MS, UPLOAD_SOURCE_BYTES, WORKLOADS, build_plan, destinations
from a126_perf_report import distribution, report


DIGEST = "a" * 64
MS = 1_000_000


def make_capture(cell, run=1, evidence="fixture"):
    peers = destinations(cell["topology"])
    upload = cell["workload"] in ("upload", "interrupted")
    counters = dict(cpu_ns=1, gpu_ns=2, peak_memory_bytes=3, file_bytes=4, missed_frames=5)
    row = dict(**cell, evidence=evidence, device=cell["tier"], fixture="shared-room-v1",
               workload_size=str(UPLOAD_SOURCE_BYTES) if upload else "fixture-size-v1",
               versions=dict.fromkeys(("blendity", *peers), "fixture-build"),
               settings="identical-input", profile_settings=cell["profile"], edits={},
               resources={name: dict(counters) for name in ("sender", *peers)},
               final={peer: [] for peer in peers}, interruption=None,
               slow_interval_ms=SLOW_INTERVAL_MS if cell["slow"] else 0)
    events = []
    for index, (action, kind, _) in enumerate(WORKLOADS[cell["workload"]], 1):
        row["edits"][action] = [index, 1]
        start = index * 1_000
        for peer in peers:
            delay = 200 if peer == cell["slow"] else 0
            stages = [("input", start, 8, 0)]
            final_start = start + 10
            final_revision = 8
            if kind in ("complex", "texture"):
                stages += [("preview_transfer", start + 1, 8, 10),
                           ("preview_applied", start + 2 + delay, 8, 0),
                           ("preview_rendered", start + 3 + delay, 8, 0)]
                final_start += 250
            if kind == "complex":
                final_revision = 9
                stages.append(("release", start + 253, final_revision, 0))
            finish = final_start + 2 + delay
            payload = 500
            if kind == "texture":
                finish += 4_000
                payload = MIN_UPLOAD_BYTES
            stages += [("transfer", final_start, final_revision, payload),
                       ("applied", finish - 1, final_revision, 0),
                       ("rendered", finish, final_revision, 0)]
            events.extend(dict(v=1, run=run, epoch=1, destination=peer, object=index, edit=1,
                               revision=revision, kind=kind, stage=stage, ns=time * MS, bytes=size)
                          for stage, time, revision, size in stages)
            row["final"][peer].append(dict(object=index, revision=final_revision,
                                           ns=finish * MS, expected_digest=DIGEST,
                                           observed_digest=DIGEST, method="fixture readback"))
    if cell["workload"] == "interrupted":
        row["interruption"] = dict(object=row["edits"]["complex"][0], edit=2,
                                   input_ns=2_200 * MS, cancel_ns=2_400 * MS,
                                   expected_digest=DIGEST,
                                   observed={peer: dict(ns=2_500 * MS, digest=DIGEST,
                                                        method="fixture readback") for peer in peers})
    return row, events


def manifest(row):
    return dict(v=1, runs={"1": row})


def cell(**values):
    return dict(profile="balanced", tier="lower", cache="cold", workload="room",
                topology="unity", slow=None) | values


class PerfReportTest(unittest.TestCase):
    def test_complete_fixture_reports_each_destination_and_final_after_release(self):
        row, events = make_capture(cell(workload="upload", topology="all", slow="unreal"))
        result = report(manifest(row), reversed(events))
        run = result["runs"][0]
        self.assertEqual(run["evidence"], "fixture")
        self.assertFalse(result["complete"])
        for peer, stats in run["destinations"].items():
            self.assertEqual(stats["issues"], [])
            self.assertEqual(stats["transferred_bytes"], MIN_UPLOAD_BYTES + 1_520)
            self.assertEqual(stats["resources"]["missed_frames"], 5)
            self.assertEqual(stats["observed_final"][-1]["revision"], 9)
            self.assertEqual(stats["latency"]["complex_final"]["median_ns"],
                             (209 if peer == "unreal" else 9) * MS)
            self.assertEqual(stats["latency"]["first_transform"]["target_misses"], int(peer == "unreal"))

    def test_missing_render_or_inconsistent_shared_edit_does_not_certify(self):
        row, events = make_capture(cell(topology="all"))
        for event in events:
            if event["destination"] == "unity" and event["stage"] == "input":
                event["ns"] -= 1
        events = [event for event in events if not (event["destination"] == "godot"
                  and event["kind"] == "mesh" and event["stage"] == "rendered")]
        run = report(manifest(row), events)["runs"][0]
        self.assertEqual(run["evidence"], "partial")
        self.assertTrue(run["issues"])
        self.assertTrue(any("missing stages" in issue for issue in run["destinations"]["godot"]["issues"]))

    def test_stale_content_revision_and_stage_order_are_reported(self):
        row, events = make_capture(cell())
        row["final"]["unity"][0]["revision"] = 7
        row["final"]["unity"][1]["observed_digest"] = "b" * 64
        next(event for event in events if event["kind"] == "delete" and event["stage"] == "rendered")["ns"] = 1
        run = report(manifest(row), events)["runs"][0]
        issues = run["destinations"]["unity"]["issues"]
        self.assertIn("final readback mismatch for object 1", issues)
        self.assertIn("final readback mismatch for object 2", issues)
        self.assertIn("delete: trace stages out of timestamp order", issues)

    def test_cancel_restores_room_and_slow_setting_requires_observation(self):
        row, events = make_capture(cell(workload="interrupted", topology="all", slow="godot"))
        self.assertTrue(report(manifest(row), events)["runs"][0]["verified"])
        row["interruption"]["observed"]["unity"]["digest"] = "b" * 64
        for event in events:
            if event["destination"] == "godot" and event["stage"] in ("applied", "rendered"):
                event["ns"] -= 200 * MS
        summaries = report(manifest(row), events)["runs"][0]["destinations"]
        self.assertTrue(any("cancelled edit" in issue for issue in summaries["unity"]["issues"]))
        self.assertTrue(any("delay was not observed" in issue for issue in summaries["godot"]["issues"]))

    def test_plan_and_full_coverage_require_matched_live_profiles(self):
        planned = build_plan()["cells"]
        self.assertEqual(len(planned), 1040)
        self.assertEqual(len({tuple(row.values()) for row in planned}), len(planned))
        rows, events = {}, []
        for index, slot in enumerate(planned, 1):
            row, captured = make_capture(slot, index, evidence="live")
            rows[str(index)] = row
            events.extend(captured)
        result = report(dict(v=1, runs=rows), events)
        self.assertTrue(result["complete"])
        rows["1"]["device"] = "different-device"
        result = report(dict(v=1, runs=rows), events)
        self.assertFalse(result["complete"])
        self.assertEqual(len(result["missing_cells"]), 4)
        rows["1"]["evidence"] = "fixture"
        self.assertFalse(report(dict(v=1, runs=rows), events)["complete"])


    def test_release_must_overlap_upload_even_when_final_display_lags(self):
        for workload in ("upload", "interrupted"):
            with self.subTest(workload=workload):
                row, events = make_capture(cell(workload=workload))
                upload_finish = next(event["ns"] for event in events
                                     if event["kind"] == "texture" and event["stage"] == "applied")
                complex_stages = {event["stage"]: event for event in events
                                  if event["kind"] == "complex"}
                for offset, stage in enumerate(("transfer", "applied", "rendered"), 1):
                    complex_stages[stage]["ns"] = upload_finish + offset * MS
                row["final"]["unity"][-1]["ns"] = complex_stages["rendered"]["ns"]
                self.assertTrue(report(manifest(row), events)["runs"][0]["verified"])
                complex_stages["release"]["ns"] = upload_finish
                run = report(manifest(row), events)["runs"][0]
                self.assertFalse(run["verified"])
                self.assertIn("complex release occurred outside the upload window",
                              run["destinations"]["unity"]["issues"])

    def test_complete_matrix_rejects_reused_tier_device_and_mixed_receiver_packages(self):
        rows, events = {}, []
        for index, slot in enumerate(build_plan()["cells"], 1):
            row, captured = make_capture(slot, index, evidence="live")
            row["device"] = "same-host-both-tiers"
            rows[str(index)] = row
            events.extend(captured)
        result = report(dict(v=1, runs=rows), events)
        self.assertEqual(result["missing_cells"], [])
        self.assertFalse(result["complete"])
        self.assertIn("device 'same-host-both-tiers' was used for both hardware tiers",
                      result["qualification_issues"])

        for row in rows.values():
            row["device"] = row["tier"]
            if row["topology"] == "all":
                row["versions"]["unity"] = "different-package"
        result = report(dict(v=1, runs=rows), events)
        self.assertEqual(result["missing_cells"], [])
        self.assertFalse(result["complete"])
        self.assertTrue(any("unity receiver package varies across cells" in issue
                            for issue in result["qualification_issues"]))

    def test_validation_rejects_invalid_record_and_duplicate_stage(self):
        row, events = make_capture(cell())
        malformed = deepcopy(events)
        malformed[0]["revision"] = True
        with self.assertRaisesRegex(ValueError, "invalid trace revision"):
            report(manifest(row), malformed)
        with self.assertRaisesRegex(ValueError, "duplicate stage"):
            report(manifest(row), events + events[:1])

    def test_nearest_rank_p95_and_strict_thresholds(self):
        row = distribution("first_mesh", [n * MS for n in range(32, 52)])
        self.assertEqual(row["median_ns"], 41.5 * MS)
        self.assertEqual(row["p95_ns"], 50 * MS)
        self.assertEqual(row["worst_ns"], 51 * MS)
        self.assertEqual(row["target_misses"], 2)
        self.assertEqual(distribution("first_transform", [33 * MS])["target_misses"], 0)

    def test_cli_accepts_split_v1_jsonl_without_writing_inputs(self):
        row, events = make_capture(cell())
        with tempfile.TemporaryDirectory(dir=Path(__file__).parent) as scratch:
            paths = [Path(scratch) / name for name in ("runs.json", "sender.jsonl", "receiver.jsonl")]
            docs = [json.dumps(manifest(row))]
            for sender in (True, False):
                docs.append("\n".join(json.dumps(event) for event in events
                                      if (event["stage"] in ("input", "transfer")) == sender))
            for path, doc in zip(paths, docs):
                path.write_text(doc, encoding="utf-8")
            command = [sys.executable, "-B", str(TOOLS / "a126_perf_report.py"), *map(str, paths)]
            result = subprocess.run(command, capture_output=True, text=True, check=True)
            self.assertEqual(json.loads(result.stdout)["runs"][0]["evidence"], "fixture")
            self.assertEqual(subprocess.run(command + ["--require-live"], capture_output=True).returncode, 1)
            self.assertEqual([path.read_text(encoding="utf-8") for path in paths], docs)


if __name__ == "__main__":
    unittest.main()
