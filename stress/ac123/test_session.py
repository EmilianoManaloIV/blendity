# SPDX-License-Identifier: GPL-2.0-or-later
"""Synthetic evidence only. No benchmark or editor runs."""
from pathlib import Path
import sys
import unittest
from contextlib import redirect_stderr
from io import StringIO
from tempfile import TemporaryDirectory
from unittest.mock import patch

import session

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools/ac123"))
import compare


def summary(revision, backend="jolt"):
    files = dict(driver=revision, release=revision, build_log=revision)
    data = dict(build=dict(files, backend=backend, revision=revision), hashes=files,
                protocol="v1", plan={}, machine="A", models={}, model_sha256="mesh",
                python="3", log_sha256="window")
    data["series"] = {f"{name}/{phase}": dict(output_sha256="shape", parts=2,
                      median_ms=0.05, p95_ms=0.1, resolution_ms=0.001, peak_bytes=100)
                      for name, phase in compare.bench.cases(data)}
    return data


class MatchedRuns(unittest.TestCase):
    def test_invalid_capture_exits_two(self):
        with TemporaryDirectory() as folder:
            raw = Path(folder) / "rows"
            manifest = Path(folder) / "manifest"
            raw.write_text("null")
            manifest.write_text("{}")
            args = ["compare.py", str(manifest), str(raw)] + [str(raw)] * 3
            with patch.object(sys, "argv", args), redirect_stderr(StringIO()) as stderr:
                with self.assertRaises(SystemExit) as error:
                    compare.main()
            self.assertEqual(error.exception.code, 2)
            self.assertIn("expected manifest and row objects", stderr.getvalue())

    def test_strict_threshold_and_metrics(self):
        a, b = summary("base"), summary("new")
        b["series"]["door/cold"].update(p95_ms=0.11, median_ms=0.075, peak_bytes=150)
        for key in ("door/warm", "batch/cold", "door/physics", "door/edit"):
            b["series"][key]["p95_ms"] = 0.110001
        result = compare.compare(a, b)
        rows = result["comparisons"]
        self.assertEqual(result["candidate"]["series"]["door/cold"]["parts"], 2)
        self.assertEqual(rows["door/cold"]["action"], "report")
        self.assertAlmostEqual(rows["door/cold"]["median_delta_ms"], 0.025)
        self.assertEqual(rows["door/cold"]["peak_delta_bytes"], 50)
        self.assertEqual(rows["door/edit"]["action"], "report")
        for key in ("door/warm", "batch/cold", "door/physics"):
            self.assertEqual(rows[key]["action"], "repeat reversed")

    def test_unresolved_and_changed_work(self):
        a, b = summary("base", "none"), summary("new", "none")
        a["series"]["door/cold"]["p95_ms"] = 0
        b["series"]["door/warm"].update(median_ms=0.001, p95_ms=0.001)
        b["series"]["batch/edit"]["parts"] += 1
        b["series"]["door/edit"]["output_sha256"] = "different"
        rows = compare.compare(a, b)["comparisons"]
        self.assertNotIn("door/physics", rows)
        for key in ("door/cold", "door/warm", "batch/edit", "door/edit"):
            with self.subTest(key=key):
                self.assertIsNone(rows[key]["p95_percent"])

    def test_reject_mismatches_and_missing_data(self):
        a = summary("base")
        for field in ("machine", "model_sha256", "log_sha256"):
            with self.subTest(field=field), self.assertRaises(ValueError):
                compare.compare(a, dict(summary("new"), **{field: "other"}))
        b = summary("new")
        del b["series"]["door/physics"]
        with self.assertRaises((KeyError, ValueError)):
            compare.compare(a, b)


def session_log():
    yield "AC0968 0 before 0 500"
    for i in range(1, 1001):
        if i % 100 == 1:
            yield f"AC0968 {i} cancel 16700000 0"
            for _ in range(10):
                yield f"AC0968 {i} settle 1000000 0"
            yield f"AC0968 {i} after_cancel 0 600"
        yield f"AC0968 {i} request {i * 100000} 0"
        if i == 1:
            yield "AC0968 1 wait 2000000 0"
        if i % 100 == 0:
            yield f"AC0968 {i} checkpoint 0 700"
    yield "AC0968 1000 end 0 480"
    yield "AC0968 complete"


class SessionEvidence(unittest.TestCase):
    def test_frames_and_residency(self):
        result = session.summarize(session_log())
        frames = result["headless"]
        self.assertEqual(frames["request"], dict(n=1000, median_ms=50.05, p95_ms=95,
                                                max_ms=100, over_16_7_ms=833))
        self.assertEqual(frames["cancel"]["over_16_7_ms"], 0)
        self.assertEqual(frames["settle"]["n"], 100)
        self.assertEqual(frames["wait"]["n"], 1)
        self.assertEqual(len(result["memory"]), 22)
        self.assertEqual(result["memory"][1]["resident_bytes"], 600)
        self.assertEqual(result["growth_bytes"], -20)

    def test_incomplete_or_corrupt_session(self):
        rows = list(session_log())
        for bad in ([], rows[:-1], rows[:2] + rows[3:], rows + rows,
                    ["AC0968 0 before 0 0"] + rows[1:],
                    rows[:1] + ["AC0968 1 cancel -1 0"] + rows[2:]):
            with self.assertRaises(ValueError):
                session.summarize(bad)


if __name__ == "__main__":
    unittest.main()
