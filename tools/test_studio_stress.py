# SPDX-License-Identifier: GPL-2.0-or-later
"""Synthetic stress receipts only. Does not launch a native binary."""
import tempfile
from pathlib import Path
import unittest

import studio_stress as stress


class StressTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        self.plan = dict(sections=["raster", "raster_tiles"], source="a"*40,
                         exe="fixture", sha256="b"*64, threads=4)
        self.baseline = self.root / "base.md"
        self.baseline.write_text("### Tiles\n| Item | ms |\n|---|---|\n| Draw | 5 |\n")

    def make(self, name, names, text, rows="Tiles,Draw,10\n", threads=4):
        folder = self.root / name
        project = folder / "temp/blendity_stress/project"
        project.mkdir(parents=True)
        stress.save(folder / "exit.json", dict(argv=stress.command(folder, self.plan), exit=0,
                    sha256=self.plan["sha256"], source=self.plan["source"], project=str(project)))
        (folder / "run.log").write_text("".join(f"[stress] {n} {mark} at 1.0 s\n"
                    for n in names for mark in ("started", "done")))
        for filename in ("latest.md", "report_0000.md"):
            (folder / filename).write_text(f"# Blendity stress test report\nThreads: {threads}  \nMode: full  \n" + text +
                                          "\n---\nTotal run time: 2.0 s\n")
        (folder / "report_0000.csv").write_text("section,values...\n" + rows)
        return folder

    def test_registry_includes_named_windows_and_rejects_unknown_syntax(self):
        names = stress.registry(stress.SOURCE.read_text(encoding="utf-8"))
        self.assertTrue({"present", "gpu_raster", "windows", "asset_windows", "posing"} <= set(names))
        for text in ("", 'T tests[] = {{"x", f},{"x", g}};', 'T tests[] = {{"x", f},NEW_SECTION};'):
            with self.assertRaises(ValueError):
                stress.registry(text)

    def test_only_actual_timings_and_smart_uv_header(self):
        self.baseline.write_text(
            "## UV\n| case | faces | islands | CG ms | Eigen ms |\n|---|---|---|---|---|\n"
            "| Smart UV torus (subdiv 2) | 20 | 2 | 3 |\n| grid | 24 | 1 | 6 | 7 |\n"
            "## Modes\n| case | ms | budget ms | target ms | result |\n|---|---|---|---|---|\n"
            "| Paint | 1 | 25 | 30 | NOT STARTED |\n| Move | 40 | 25 | 30 | NOT MET |\n")
        tables = stress.comparison_tables(self.baseline)
        uv = list(stress.perf_suite.keyed_rows(tables["UV"]))
        self.assertEqual([k[0][3] for k in uv], ["Smart UV Project ms", "CG ms"])
        modes = list(stress.perf_suite.keyed_rows(tables["Modes"]).values())
        self.assertEqual([r[1] for r in modes], [["Move", "40", "", "", "NOT MET"]])
        for message in ("NOT STARTED", "NOT MET", "not built"):
            self.assertRegex(message, stress.ALERT)

    def test_overlap_deduplicated_and_ranked_in_milliseconds(self):
        tiles = "## Tiles\n| Item | ms |\n|---|---|\n| Draw | 10 |\n"
        self.make("raster_tiles", ["raster_tiles"], tiles)
        self.make("raster", self.plan["sections"], tiles + "## Main\n| Item | total s |\n|---|---|\n| Load | 1 |\n",
                  "Tiles,Draw,10\nMain,Load,1\n")
        report = stress.audit(self.root, self.plan, self.baseline)
        self.assertFalse(report["incomplete"])
        self.assertEqual([r["ms"] for r in report["slow_rows"]], [1000, 10])
        self.assertEqual(len(report["findings"]), 1)
        self.assertEqual([r["row"] for r in report["unmatched_rows"]], ["Load"])

    def test_unrelated_baseline_and_geometry_errors_require_review(self):
        text = "## Mesh\n| Item | ms | problems | new overlaps |\n|---|---|---|---|\n| Cut | 10 | 9 | 0 |\n"
        for name in self.plan["sections"]:
            self.make(name, [name], text, "Mesh,Cut,10,9,0\n")
        report = stress.audit(self.root, self.plan, self.baseline)
        self.assertFalse(report["incomplete"])
        self.assertEqual(len(report["unmatched_rows"]), 2)
        for receipt in report["receipts"].values():
            self.assertEqual(receipt["review_lines"], ["Mesh / Cut: problems = 9"])

    def test_note_only_problem_counts_in_both_outputs(self):
        text = "## Tiles\n| Item | ms |\n|---|---|\n| Draw | 10 |\n"
        folder = self.make("raster", ["raster"], text)
        outputs = [folder / name for name in ("latest.md", "report_0000.md", "run.log")]
        originals = [p.read_text() for p in outputs]
        for count in (0, 3, 10):
            note = f"Odd settings: 100 runs, {count} problems."
            for path, original in zip(outputs, originals):
                if path.suffix == ".md":
                    path.write_text(original.replace("\n---", f"\n> {note}\n---"))
                else:
                    path.write_text(original + f"  -> {note}\n")
            lines = stress.inspect(folder, self.plan)["review_lines"]
            self.assertEqual(len(lines), 2 if count else 0)
            self.assertEqual(bool(stress.ALERT.search(f"LoopTools problems in all rows: {count} (must stay 0).")), bool(count))

    def test_wrong_worker_count_or_unrelated_csv(self):
        text = "## Tiles\n| Item | ms |\n|---|---|\n| Draw | 10 |\n"
        folder = self.make("raster", ["raster"], text, threads=17)
        with self.assertRaisesRegex(ValueError, "thread count"):
            stress.inspect(folder, self.plan)
        folder = self.make("raster_tiles", ["raster_tiles"], text, "Other,Draw,10\n")
        with self.assertRaisesRegex(ValueError, "CSV missing"):
            stress.inspect(folder, self.plan)

    def test_quoted_cells_and_csv_only_survey_rows(self):
        text = '## Tools, all\n| Name | ms |\n|---|---|\n| A, "B" | 3 |\n'
        rows = 'Tools, all,"A, ""B""",3\nTools, all,Hidden,1\n'
        folder = self.make("raster", ["raster"], text, rows)
        self.assertFalse(stress.inspect(folder, self.plan)["review_lines"])
        folder = self.make("raster_tiles", ["raster_tiles"], text + '| A, "B" | 3 |\n', rows)
        with self.assertRaisesRegex(ValueError, "CSV missing"):
            stress.inspect(folder, self.plan)

    def test_buffered_space_before_completion_preserves_marker_checks(self):
        self.plan["sections"] = ["curved"]
        folder = self.make("curved", ["curved"], "## Tiles\n| Item | ms |\n|---|---|\n| Draw | 10 |\n")
        path = folder / "run.log"
        start, done = path.read_text().splitlines()
        path.write_text(f"{start}\n {done}\n -> projected draw: refused\n")
        self.assertEqual(stress.inspect(folder, self.plan)["executed"], ["curved"])
        for bad in (f"{start}\n note: {done}", f"{start}\n {done} extra", f"{start}\n {done}\n {done}",
                    f"{start}\n {done}\n {done} extra", f" {done}\n{start}", f"{start}\n {done.replace('curved', 'other')}"):
            with self.subTest(log=bad), self.assertRaisesRegex(ValueError, "progress markers"):
                path.write_text(bad)
                stress.inspect(folder, self.plan)

    def test_linux_completion_inside_a_buffered_report_note(self):
        self.plan["sections"] = ["curved"]
        tail = ("d draw: Utah teapot, view (0.00 -0.71 -0.71), radius 8%, closest: "
                "the cut can't follow the surface between two points")
        text = ("## Curved surfaces\n| mesh | problems |\n|---|---|\n| sphere | 2 |\n"
                f"\n> projecte{tail}\n")
        folder = self.make("curved", ["curved"], text, "Curved surfaces,sphere,2\n")
        path = folder / "run.log"
        start, done = "[stress] curved started at 0.0 s", "[stress] curved done at 5.5 s"
        split = f"  -> projecte{done}\n{tail}\n"
        path.write_text(start + "\n" + split)
        receipt = stress.inspect(folder, self.plan)
        self.assertEqual(receipt["executed"], ["curved"])
        self.assertEqual(receipt["review_lines"], ["Curved surfaces / sphere: problems = 2"])
        for bad in (split.replace("Utah", "Other"), split.replace(tail, ""), split.replace("  -> ", "  :> "),
                    split.replace("5.5", "5x5"), split.replace(done, done + done), split + split,
                    split + done, split + split.replace("5.5", "5x5")):
            with self.subTest(log=bad), self.assertRaisesRegex(ValueError, "progress markers"):
                path.write_text(start + "\n" + bad)
                stress.inspect(folder, self.plan)
        path.write_text(split.replace(done, start) + done)
        with self.assertRaisesRegex(ValueError, "progress markers"):
            stress.inspect(folder, self.plan)

    def test_indented_subrows_match_native_csv_exactly(self):
        self.plan["sections"] = ["unity_export", "modifiers_ngon"]
        title = "Unity export (round 504)"
        text = (f"## {title}\n| import part | objects | ms |\n|---|---|---|\n"
                "|   make_objects | 100 | 0.1 |\n|   make_objects | 1000 | 1.0 |\n")
        rows = f"{title},  make_objects,100,0.1\n{title},  make_objects,1000,1.0\n"
        folder = self.make("unity_export", ["unity_export"], text, rows)
        self.assertFalse(stress.inspect(folder, self.plan)["review_lines"])
        for bad in (rows.replace("  make_objects", "make_objects", 1), rows.replace("0.1", "0.2"),
                    rows.splitlines()[0] + "\n"):
            with self.subTest(rows=bad), self.assertRaisesRegex(ValueError, "CSV missing"):
                (folder / "report_0000.csv").write_text("section,values...\n" + bad)
                stress.inspect(folder, self.plan)

        title = "Modifiers, n-gon tools and shapes on odd meshes"
        text = (f"## {title}\n| mesh | ops | problems | max ms |\n|---|---|---|---|\n"
                '|   then each deform | 1 | 0 | 2.50 |\n|   retry, "full" | 1 | 2 | 3.50 |\n')
        rows = f'{title},  then each deform,1,0,2.50\n{title},"  retry, ""full""",1,2,3.50\n'
        folder = self.make("modifiers_ngon", ["modifiers_ngon"], text, rows)
        self.assertEqual(stress.inspect(folder, self.plan)["review_lines"],
                         [f'{title} /   retry, "full": problems = 2'])

    def test_missing_skipped_and_misdirected(self):
        folder = self.make("raster", ["raster"], "## Draw\nNo display: nothing measured.\n")
        result = stress.audit(self.root, self.plan, self.baseline)
        self.assertIn("raster_tiles", result["incomplete"])
        self.assertTrue(result["receipts"]["raster"]["review_lines"])
        path = folder / "run.log"
        log = path.read_text()
        for bad in (log.replace("raster", "raster_tiles"), log + log, log.splitlines()[0]):
            path.write_text(bad)
            with self.assertRaises(ValueError):
                stress.inspect(folder, self.plan)

    def test_quick_or_failed_runs_do_not_count(self):
        folder = self.make("raster", ["raster"], "## Draw\n")
        for filename in ("latest.md", "report_0000.md"):
            path = folder / filename
            path.write_text(path.read_text().replace("Mode: full", "Mode: quick"))
        with self.assertRaises(ValueError):
            stress.inspect(folder, self.plan)
        path = folder / "exit.json"
        path.write_text(path.read_text().replace('"exit": 0', '"exit": 1'))
        with self.assertRaisesRegex(ValueError, "failed run"):
            stress.inspect(folder, self.plan)


if __name__ == "__main__":
    unittest.main()
