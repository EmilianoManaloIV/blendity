# SPDX-License-Identifier: GPL-2.0-or-later
"""Native stress report shapes, no native programs."""
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import studio_stress as stress


VGROUPS = "Vertex groups through every Edit Mode operator"
CHECKS = ["mesh", "ops", "size errors", "bad weights", "moved weights"]
DAB = ["Weight Paint on 49922 vertices: a dab / a stroke's press and release (ms)", "0.20", "5.20", "-", "-"]
SUBD = ["Subdivision of 25022 vertices: no groups / two groups carried (ms)", "8.54", "213.48", "-", "-"]


class TimingTests(unittest.TestCase):
    def audit(self, report, baseline):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "fixture").mkdir()
            (root / "fixture/latest.md").write_text(report, encoding="utf-8")
            path = root / "baseline.md"
            path.write_text(baseline, encoding="utf-8")
            with patch.object(stress, "inspect", return_value={"executed": ["fixture"]}):
                return stress.audit(root, {"sections": ["fixture"]}, path)

    def test_only_durations_contribute_to_rank_and_first_regression(self):
        header = ("## Draw\n| item | faces of the piece's mesh | samples / s | ms / frame | total s | frames |\n"
                  "|---|---|---|---|---|---|\n")
        result = self.audit(header + "| draw | 70656 | 1751.1 | 20 | 0.4 | 300 |\n",
                            header + "| draw | 10 | 24 | 5 | 0.4 | 300 |\n")
        self.assertEqual([r["ms"] for r in result["slow_rows"]], [400, 20])
        self.assertEqual([f[3] for f in result["findings"]], ["ms / frame"])
        for name in ("samples/s", "samples / ms", "points per s", "frames", "bytes", "MB", "ms or s",
                     "face\u2019s vertices", "fps"):
            with self.subTest(name=name):
                self.assertIsNone(stress.duration_scale(name))

    def test_native_appended_rows_keep_real_counters_and_csv(self):
        cube = ["cube", "47", "2", "0", "0"]
        rows = [DAB, SUBD, cube]
        csv = [VGROUPS + "," + ",".join(row) for row in rows]
        tables = {VGROUPS: [stress.perf_suite.HEADER + CHECKS, *rows]}
        self.assertEqual(stress.check_rows(tables, csv), [VGROUPS + " / cube: size errors = 2"])
        with self.assertRaisesRegex(ValueError, "CSV missing"):
            stress.check_rows(tables, csv[1:])
        header = f"## {VGROUPS}\n| " + " | ".join(CHECKS) + " |\n|---|---|---|---|---|\n"
        report = header + "".join("| " + " | ".join(row) + " |\n" for row in rows)
        result = self.audit(report, report)
        self.assertFalse(result["unmatched_rows"])
        self.assertEqual([r["ms"] for r in result["slow_rows"]], [213.48, 8.54, 5.2, 0.2])
        for bad in (DAB[:-1], DAB[:-1] + ["1"], ["other (ms)", *DAB[1:]], [DAB[0], "1x", *DAB[2:]]):
            with self.subTest(row=bad), self.assertRaisesRegex(ValueError, "vertex group timing"):
                stress.measurement_tables({VGROUPS: [stress.perf_suite.HEADER + CHECKS, bad]})

    def test_line_art_budget_counter_stays_visible(self):
        head = ["anime / manga pass (1920x1080, 8 threads)", "ms", "vs Edge Outline", "problems"]
        row = ["Line Art", "45.38", "2.96", "1"]
        tables = {"Filters": [stress.perf_suite.HEADER + head, row]}
        self.assertEqual(stress.check_rows(tables, ["Filters,Line Art,45.38,2.96,1"]),
                         ["Filters / Line Art: problems = 1"])


if __name__ == "__main__":
    unittest.main()
