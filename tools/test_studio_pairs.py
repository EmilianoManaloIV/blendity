# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline 0864 controls. No probe or timed process."""
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
from types import SimpleNamespace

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

    def capture(self, argv, **kwargs):
        # Exercise both CLIs without launching either subprocess.
        if argv[1] == "-B":
            with patch.object(pairs.sys, "argv", argv[2:]):
                pairs.bench.main()
            return
        route = argv[1]
        if route == "seed":
            project = kwargs["cwd"] / "project"
            (project / "Assets/Scenes").mkdir(parents=True)
            (project / "Assets/Scenes/Entry.scene").write_bytes(b"sphere")
            (project / "Blendity.project").write_bytes(b"Assets/Scenes/Entry.scene")
        log = samples(route) + PROOF.get(route, "")
        if route == "uv":
            log += "".join(f"coverage {name} 0.5\n" for name, _ in pairs.bench.EXPECTED["uv"])
        return SimpleNamespace(stdout=(log + "0866-pass," + route + "\n").encode(), returncode=0)

    def test_capture_rechecks_inputs_renderer_and_frame_boundaries(self):
        root = self.root / "capture"
        probe = str(self.root / "plan.json")
        args = SimpleNamespace(threads=4, settings="fixture", baseline=(probe, "a"*40), candidate=(probe, "b"*40))
        # Leave platform.processor() free to use the real subprocess module for uname.
        runner = SimpleNamespace(run=self.capture, PIPE=pairs.subprocess.PIPE, STDOUT=pairs.subprocess.STDOUT)
        with patch.object(pairs, "subprocess", runner), patch.object(pairs.bench, "subprocess", runner):
            pairs.collect(root, args)
        report = pairs.audit(root)
        self.assertIn("GPU", report["skipped"])
        slot = root / "0-AA-0"
        path = slot / "results.json"
        original = path.read_text()
        routes = json.loads(original)["evidence"][0]["routes"]
        cold, warm = routes["project"]["events"][:2]
        self.assertEqual((cold["phase"], warm["phase"]), ("cold", "repeat"))
        self.assertEqual((cold["input_ms"], cold["first_feedback_ms"], cold["first_usable_frame_ms"],
                          cold["completion_ms"], cold["process_peak_bytes"]), (0, 1, 1, 1, 4096))
        self.assertIsNone(routes["import"]["events"][0]["first_feedback_ms"])
        self.assertEqual(routes["shade"]["events"][0]["phase"], "repeat")
        for field, value in (("renderer", "GPU"), ("first_usable_frame_ms", None), ("completion_ms", 42)):
            receipt = json.loads(original)
            receipt["evidence"][0]["routes"]["draw"]["events"][0][field] = value
            path.write_text(json.dumps(receipt))
            with self.assertRaisesRegex(ValueError, "evidence mismatch"):
                pairs.audit(root)
        receipt = json.loads(original)
        receipt["evidence"][0]["routes"]["shade"]["events"].pop()
        path.write_text(json.dumps(receipt))
        with self.assertRaisesRegex(ValueError, "evidence mismatch"):
            pairs.audit(root)
        receipt = json.loads(original)
        receipt["hardware"]["host"] += "-other"
        path.write_text(json.dumps(receipt))
        with self.assertRaisesRegex(ValueError, "platform or output changed"):
            pairs.audit(root)
        path.write_text(original)
        log = slot / "0/draw.log"
        data = log.read_bytes()
        log.write_bytes(data + b"unexpected extra output")
        with self.assertRaisesRegex(ValueError, "evidence mismatch"):
            pairs.audit(root)
        log.write_bytes(data)
        for name in report["proof"]["inputs"]:
            file = slot / "0/project" / name
            data = file.read_bytes()
            file.write_bytes(data + b"altered")
            with self.assertRaisesRegex(ValueError, "evidence mismatch"):
                pairs.audit(root)
            file.write_bytes(data)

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
