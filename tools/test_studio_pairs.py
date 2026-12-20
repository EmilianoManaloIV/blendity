# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline 0864 controls. No probe or timed process."""
import json
from pathlib import Path
import tempfile
import unittest

import studio_pairs as pairs
from test_bench_studio import PROOF, samples


class ComparisonTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        plan = dict(pairs=pairs.PAIRS, threads=4, settings="fixture", runner_sha256=pairs.bench.digest(pairs.RUNNER))
        for role in "AB":
            plan[role] = dict(source=role.lower()*40, sha256=role.lower()*64, probe=role)
        (self.root / "plan.json").write_text(json.dumps(plan))
        for slot, role in pairs.slots():
            folder = self.root / slot
            (folder / "0/project").mkdir(parents=True)
            (folder / "0/.studio-0866").touch()
            receipt = dict(engine_source=plan[role]["source"], sha256=plan[role]["sha256"], system="fixture",
                           command=[str(pairs.RUNNER), role, str(folder), "--passes", "1",
                                    "--source", plan[role]["source"], "--threads", "4"],
                           probe=role, threads=4, runner_sha256=plan["runner_sha256"], runs=[])
            for route in pairs.bench.EXPECTED:
                log = samples(route) + PROOF.get(route, "")
                if role == "B":
                    log = log.replace(",1,0,2,4096", ",2,0,2,4096")
                if route == "uv":
                    log += "".join(f"coverage {name} 0.5\n" for name, _ in pairs.bench.EXPECTED["uv"])
                log += "0866-pass," + route + "\n"
                (folder / "0" / (route + ".log")).write_text(log)
                rows = pairs.bench.parse(route, log, 0)
                receipt["runs"].append(dict(route=route, trial=0, rows=rows))
                if route == "shade":
                    receipt["pixels"] = pairs.bench.compare_pixels(rows, None)
            (folder / "results.json").write_text(json.dumps(receipt))

    def test_reverse_pairs_keep_sign_and_exclude_controls(self):
        report = pairs.audit(self.root)
        self.assertEqual(len(report["ranking"]), 12)
        draw = next(r for r in report["ranking"] if r["operation"] == "draw_move")
        self.assertEqual(draw["baseline"]["samples"], 64)
        self.assertEqual(draw["candidate"]["p95_ms"], 2)
        self.assertEqual(draw["pair_delta_ms"], [1]*4)
        self.assertEqual(draw["control_delta_ms"], [0, 0])
        self.assertTrue(draw["all_pairs_slower_outside_controls"])

    def test_stale_slot_or_conflicting_command(self):
        path = self.root / "2-BA-0/results.json"
        receipt = json.loads(path.read_text())
        for index, value in ((2, str(self.root / "1-AB-1")), (4, "2"), (6, "a"*40), (8, "1")):
            argv = receipt["command"].copy()
            argv[index] = value
            path.write_text(json.dumps(dict(receipt, command=argv)))
            with self.assertRaisesRegex(ValueError, "planned slot"):
                pairs.audit(self.root)

    def test_require_scratch_marker_and_project(self):
        trial = self.root / "1-AB-1/0"
        marker = trial / ".studio-0866"
        marker.unlink()
        with self.assertRaisesRegex(ValueError, "scratch"):
            pairs.audit(self.root)
        marker.touch()
        (trial / "project").rmdir()
        with self.assertRaisesRegex(ValueError, "scratch"):
            pairs.audit(self.root)

    def test_changed_coverage_and_truncated_logs(self):
        path = self.root / "2-BA-0" / "0" / "uv.log"
        log = path.read_text()
        for bad in (log.replace("0.5", "0.6"), log.replace("0.5", "nan"), ""):
            path.write_text(bad)
            with self.assertRaises(ValueError):
                pairs.audit(self.root)

    def test_reject_wrong_run_identity_and_drift(self):
        path = self.root / "1-AB-1" / "results.json"
        receipt = json.loads(path.read_text())
        for key, value in (("sha256", "a"*64), ("threads", 2), ("system", "another"), ("runs", [])):
            path.write_text(json.dumps(dict(receipt, **{key: value})))
            with self.assertRaises(ValueError):
                pairs.audit(self.root)
        receipt["runs"][1]["rows"][0]["wall_ms"] = 42
        path.write_text(json.dumps(receipt))
        with self.assertRaises(ValueError):
            pairs.audit(self.root)


if __name__ == "__main__":
    unittest.main()
