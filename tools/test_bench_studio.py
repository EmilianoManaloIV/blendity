# SPDX-License-Identifier: GPL-2.0-or-later
"""Synthetic checks only. Never starts the probe."""
import tempfile
import unittest
from pathlib import Path

from bench_studio import EXPECTED, make_grid, parse


class StudioTests(unittest.TestCase):
    def test_each_route_has_exact_counts_and_a_final_success_marker(self):
        for route, expected in EXPECTED.items():
            log = "".join(f"0866,{name},{work},1,0,2,4096\n" for name, work in expected)
            marker = "0866-pass," + route + "\n"
            self.assertEqual(len(parse(route, log + marker, 0)), len(expected))
            for bad in (log, log + marker * 2, log + "0866-pass,unknown\n"):
                with self.assertRaises(ValueError):
                    parse(route, bad, 0)
            with self.assertRaises(ValueError):
                parse(route, log + marker, 1)

    def test_partial_or_corrupted_capture_never_qualifies(self):
        row = "0866,obj_decode,20000,10,2,8,8192\n"
        end = "0866-pass,import\n"
        for bad in (end, end + row, row * 2 + end, row.replace("20000", "19999") + end,
                    row.replace("10", "nan") + end, row.replace("8192", "0") + end,
                    row.replace(",2,", ",-1,") + end):
            with self.assertRaises(ValueError):
                parse("import", bad, 0)

    def test_grid_has_two_triangles_per_cell_and_valid_indices(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "grid.obj"
            make_grid(path)
            lines = path.read_text(encoding="ascii").splitlines()
            faces = [line.split()[1:] for line in lines if line.startswith("f ")]
            self.assertEqual(sum(line.startswith("v ") for line in lines), 10201)
            self.assertEqual(len(faces), 20000)
            self.assertTrue(all(len(set(f)) == 3 and all(1 <= int(i) <= 10201 for i in f) for f in faces))


if __name__ == "__main__":
    unittest.main()
