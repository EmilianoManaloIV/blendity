# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline checks for the local perf mark report."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from perf_suite import explain_marks


START = b"perf mark start: 0.0 ms over 1 frame(s), the longest 9.0 ms\n"
MARK = b"info: perf mark open scene: 90.0 ms over 2 frame(s), the longest 58.0 ms"
FULL = (b" (input events 0.03, job landing 34.16, UI 40.20, geometry gather 5.20, Scene view 15.10, "
        b"Game view 0.00, preview 0.00, GPU path 7.00, mesh uploads 4.00, present 2.70, deferred 0.00, "
        b"undo 0.00, render start 0.00, render landing 0.00 ms)\n")


class FramePhases(unittest.TestCase):
    def test_nested_times_and_local_reference(self):
        raw = START + MARK.replace(b"open scene", b"C:/Users/secret") + FULL
        report = explain_marks(raw)
        self.assertNotIn("secret", json.dumps(report))
        self.assertEqual(report["log_sha256"], hashlib.sha256(raw).hexdigest())
        row, = report["actions"]
        self.assertEqual((row["line"], row["longest_ms"], row["detail"]), (2, 58, "full"))
        self.assertEqual(row["phases_ms"]["job landing"], 34.16)

    def test_ordinary_log_and_skips(self):
        raw = (START + MARK + b" (UI 35.0, Scene view 20.0 ms)\n" + MARK + b"\n"
               b"perf mark save: 8.0 ms over 0 frame(s), the longest 8.0 ms (no frame between the marks: one stall)")
        report = explain_marks(raw)
        self.assertEqual(report["actions"][0]["phases_ms"], {"UI": 35, "Scene view": 20})
        self.assertEqual([r["line"] for r in report["skipped"]], [3, 4])

    def test_malformed_and_concatenated(self):
        for raw in (MARK, START + START, START + MARK + FULL[:-12], START + MARK + b" (UI 4.2, UI 3.0 ms)",
                    START + MARK + FULL.replace(b"mesh uploads 4.00, ", b""),
                    START + MARK + FULL.replace(b"input events 0.03, ", b"")):
            with self.assertRaises(ValueError):
                explain_marks(raw)

    def test_bad_boundaries_and_mixed_modes(self):
        ordinary = b" (UI 35.0 ms)\n"
        for raw in (START.rstrip() + b" (bad suffix)\n" + MARK + FULL,
                    START + MARK + FULL + b"perf mark save: 8.0",
                    START + MARK + FULL + MARK + ordinary,
                    START + MARK + ordinary + MARK + FULL,
                    START.rstrip() + FULL + MARK + ordinary):
            with self.subTest(raw=raw), self.assertRaises(ValueError):
                explain_marks(raw)
        report = explain_marks(START.rstrip() + FULL + MARK + FULL)
        self.assertEqual([row["line"] for row in report["actions"]], [2])

    def test_incomplete_full_recording(self):
        for raw in (START.rstrip() + FULL + MARK + FULL + MARK, START + MARK + b"\n" + MARK + FULL):
            with self.assertRaises(ValueError):
                explain_marks(raw)

    def test_cli(self):
        with tempfile.TemporaryDirectory() as scratch:
            log = Path(scratch) / "secret.log"
            for data, expected in ((None, 2), (START, 2), (START + MARK + FULL, 0)):
                if data:
                    log.write_bytes(data)
                result = subprocess.run([sys.executable, "-B", str(Path(__file__).with_name("perf_suite.py")),
                                         "--explain", str(log)], capture_output=True)
                self.assertEqual(result.returncode, expected, result.stderr)
                self.assertNotIn(b"secret", result.stdout + result.stderr)
                if not expected:
                    self.assertEqual(json.loads(result.stdout)["actions"][0]["action"], "open scene")
