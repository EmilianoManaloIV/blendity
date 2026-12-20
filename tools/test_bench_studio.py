# SPDX-License-Identifier: GPL-2.0-or-later
"""Synthetic checks only. Never starts the probe."""
import tempfile
import unittest
from pathlib import Path

from bench_studio import EXPECTED, compare_pixels, make_grid, parse


IMAGE = "a" * 64
LIVE = "b" * 64
PROOF = {"project": "0866-edit,5,50000,1\n", "shade": f"0866-pixels,{IMAGE},{LIVE},4200\n"}


def samples(route):
    return "".join(f"0866,{name},{work},1,0,2,4096\n" for name, work in EXPECTED[route])


class StudioTests(unittest.TestCase):
    def test_each_route_has_exact_counts_and_a_final_success_marker(self):
        for route, expected in EXPECTED.items():
            log = samples(route) + PROOF.get(route, "")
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

    def test_adjustment_moves_vertices_and_one_undo_restores_source(self):
        proof = PROOF["project"]
        for bad in ("", proof * 2, proof.replace(",5,", ",0,"), proof.replace(",1", ",2"),
                    proof.replace("50000", "4")):
            with self.assertRaises(ValueError):
                parse("project", samples("project") + bad + "0866-pass,project\n", 0)

    def test_close_up_catches_disabled_live_path_and_inconsistent_pixels(self):
        proof = PROOF["shade"]
        for bad in ("", proof * 2, proof.replace(LIVE, IMAGE), proof.replace(IMAGE, "xx"),
                    proof.replace("4200", "0"), proof.replace("4200", "2073601")):
            with self.assertRaises(ValueError):
                parse("shade", samples("shade") + bad + "0866-pass,shade\n", 0)

    def test_compare_detects_drift_in_either_mode_and_different_pixel_count(self):
        log = samples("shade") + PROOF["shade"] + "0866-pass,shade\n"
        rows = parse("shade", log, 0)
        baseline = compare_pixels(rows, None)
        self.assertEqual(compare_pixels(rows, baseline), baseline)
        for old, new in ((IMAGE, "c" * 64), (LIVE, "d" * 64), ("4200", "4201")):
            with self.assertRaises(ValueError):
                compare_pixels(parse("shade", log.replace(old, new), 0), baseline)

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
