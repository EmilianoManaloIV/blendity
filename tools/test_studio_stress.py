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

    def test_smart_uv_short_rows_preserve_csv_and_warn_on_other_widths(self):
        head = ["case", "faces", "islands", "CG ms", "Eigen ms", "Eigen speed-up"]
        label = "Smart UV torus (subdiv 0)"
        for name, ms, valid in ((label, "0.3", True), ("grid", "0.3", False), (label, "-", False)):
            row = [name, "512", "14", ms]
            tables = {"UV": [stress.perf_suite.HEADER + head, row]}
            alerts = stress.check_rows(tables, ["UV," + ",".join(row)])
            self.assertEqual(bool(alerts), not valid)
            with self.assertRaisesRegex(ValueError, "CSV missing"):
                stress.check_rows(tables, [])
            routes = stress.route_coverage("uv", tables, "")
            self.assertEqual(routes[label], "measured" if valid else "unavailable")
            self.assertEqual(len(routes), 4)

    def test_cold_first_use_prepared_routes_are_distinct_from_legacy_rows(self):
        head = ["first use", "first ms", "frame after ms", "second ms", "first / second", "marked", "budget"]
        paint = ["Paint Mode (prepared surface)", "0", "1.23", "0.00", "-", "-", "ok"]
        learn = ["Research shortcut to Learn References", "120.0", "5", "10", "12", "cold", "OVER"]

        def coverage(*rows):
            tables = {"Cold": [stress.perf_suite.HEADER + head, *rows]}
            return stress.route_coverage("cold_first_use", tables, "")

        self.assertEqual(coverage(paint, learn), {paint[0]: "measured", learn[0]: "measured"})
        for first, budget, status in (("100.0", "ok", "measured"), ("100.0", "OVER", "measured"),
                                      ("100.1", "ok", "failed"), ("99.9", "OVER", "failed")):
            changed = learn.copy()
            changed[1], changed[-1] = first, budget
            self.assertEqual(coverage(paint, changed)[learn[0]], status)
        bad_times = ("", "-", "-1", "nan", "inf", "9" * 400)
        invalid = {"first ms": bad_times, "frame after ms": bad_times, "second ms": bad_times,
                   "marked": ("", "NOT STARTED", "warm"), "budget": ("", "NOT STARTED", "OK")}
        for row, other, legacy in ((paint, learn, "window: Research"), (learn, paint, "Paint Mode")):
            failed = {row[0]: "failed", other[0]: "measured"}
            with self.subTest(label=row[0]):
                expected = {row[0]: "measured", other[0]: "unavailable"}
                self.assertEqual(coverage(row), expected)
                self.assertEqual(coverage(row, [legacy, *other[1:]]), expected)
                self.assertEqual(coverage(row, [other[0] + " extra", *other[1:]]), expected)
                self.assertEqual(coverage(row, other, row), failed)
                self.assertEqual(coverage(row[:-1], other), failed)
            for column, values in invalid.items():
                for value in values:
                    with self.subTest(label=row[0], column=column, value=value):
                        broken = row.copy()
                        broken[head.index(column)] = value
                        self.assertEqual(coverage(broken, other), failed)

    def test_partial_routes_and_fallback_are_reported_inside_valid_receipts(self):
        self.plan["sections"] = ["cold_first_use", "bake"]
        text = ("## Cold\n| first use | first ms | marked |\n|---|---|---|\n"
                "| Paint Mode | 1 | NOT STARTED |\n| window: Research | 1 | NOT STARTED |\n")
        folder = self.make("cold_first_use", ["cold_first_use"], text,
                           "Cold,Paint Mode,1,NOT STARTED\nCold,window: Research,1,NOT STARTED\n")
        receipt = stress.inspect(folder, self.plan)
        self.assertEqual(receipt["routes"], {"Paint Mode": "failed", "window: Research": "unavailable"})
        self.assertFalse(stress.perf_suite.keyed_rows(stress.comparison_tables(folder / "latest.md")["Cold"]))
        folder = self.make("bake", ["bake"], "## Tiles\n| Item | ms |\n|---|---|\n| Draw | 10 |\n")
        with (folder / "run.log").open("a") as log:
            log.write("OpenImageDenoise's lightmap filter isn't available (unsupported): bakes use the A-Trous filter\n")
        self.assertIn("OIDN lightmap: unavailable", stress.inspect(folder, self.plan)["review_lines"])

    def test_reduced_build_and_device_coverage(self):
        def coverage(section, head, *rows):
            return stress.route_coverage(section, {"Test": [stress.perf_suite.HEADER + head, *rows]}, "")

        for section, head, cpu, gpu in (
            ("splats_gpu", ["device", "flatten ms", "samples / s"], ["CPU", "-", "40"], ["RTX", "12", "90"]),
            ("splat_raster", ["device", "Scene view", "median frame ms"], ["CPU", "orbit", "9"], ["card", "orbit", "4"])
        ):
            cells = ["splats", *head]
            routes = coverage(section, cells, ["100000", *cpu], ["1000000", *gpu])
            self.assertEqual(routes, {"GPU splats 100000": "unavailable", "GPU splats 1000000": "measured"})
        frames = [["1920x1080", str(i), "0.02"] for i in range(4)]
        for value in ("0.02", "-"):
            frames[0][-1] = value
            routes = coverage("ui_2d", ["size", "frame", "upload ms (priced)"], *frames)
            self.assertEqual(routes["priced UI upload 1920x1080"], "unavailable" if value == "-" else "measured")
            self.assertEqual(routes["priced UI upload 3840x2160"], "unavailable")
        self.assertEqual(coverage("windows", ["step", "within 2 px"], ["made", "no"])["window made"], "failed")
        self.assertEqual(coverage("responsiveness", ["operation", "total s"],
                                  ["Quad Remesh to 4,000 faces, the 50k sphere", "-"])["Eigen Quad Remesh"], "unavailable")
        union = "Modifier: Boolean union with a second 50k sphere on the 50k sphere"
        self.assertEqual(coverage("blender_parity", ["row", "Blendity", "unit"],
                                  [union, "-", "ms"])["50k sphere union"], "failed")

    def test_paired_baselines_require_same_reviewed_configuration_and_valid_receipts(self):
        self.plan.update(system="Linux", configuration="host A, no libs", sections=["raster"])
        text = "## Tiles\n| Item | ms |\n|---|---|\n| Draw | 10 |\n"
        self.make("raster", ["raster"], text)
        prior = self.root
        stress.save(prior / "plan.json", self.plan)
        self.root = prior / "candidate"
        self.plan["source"] = "c"*40
        self.make("raster", ["raster"], text)
        report = stress.audit(self.root, self.plan, prior)
        self.assertFalse(report["triage_only"] or report["incomplete"] or report["unmatched_rows"])
        self.assertIn("raster", report["baseline_receipts"])
        self.assertTrue(stress.audit(self.root, self.plan, self.baseline)["triage_only"])
        for change in (dict(threads=8), dict(system="Windows"), dict(configuration=""), dict(configuration="full")):
            with self.assertRaisesRegex(ValueError, "baseline"):
                stress.audit(self.root, {**self.plan, **change}, prior)
        for filename in ("latest.md", "report_0000.md", "report_0000.csv"):
            path = prior / "raster" / filename
            path.write_text(path.read_text().replace("Draw", "Other"))
        report = stress.audit(self.root, self.plan, prior)
        self.assertIn("missing baseline workload", report["incomplete"]["raster"])
        self.assertFalse(report["findings"])
        (prior / "raster/latest.md").write_text("stale")
        self.assertIn("raster", stress.audit(self.root, self.plan, prior)["incomplete"])

    def test_paired_audit_requires_every_measured_baseline_cell(self):
        self.plan.update(system="Linux", configuration="host A", sections=["raster"])
        text = "## Tiles\n| Item | setup ms | ms |\n|---|---|---|\n| Draw | 3 | {} |\n"
        self.make("raster", ["raster"], text.format("10"), "Tiles,Draw,3,10\n")
        prior = self.root
        stress.save(prior / "plan.json", self.plan)
        for index, value in enumerate(("-", "NaN", "-1", "0")):
            with self.subTest(value=value):
                self.root = prior / f"candidate-{index}"
                self.make("raster", ["raster"], text.format(value), f"Tiles,Draw,3,{value}\n")
                report = stress.audit(self.root, self.plan, prior)
                if value == "0":
                    self.assertFalse(report["incomplete"])
                else:
                    self.assertIn("Tiles / Draw / ms", report["incomplete"].get("raster", ""))
                    self.assertFalse(report["findings"])

    def test_paired_workloads_validate_complete_timing_cells(self):
        def table(column, value):
            return {"Link": [stress.perf_suite.HEADER + ["case", column], ["link off", value]]}

        for column, baseline, invalid in (
            ("frame ms (mean / most)", "10 / 15", ["10 / -", "10 / NaN", "10 / -1", "10", "10 / 1e309"]),
            ("ms", "10", ["1e309", "10ms", "10 / 15", "9" * 400]),
            ("of it up / kernel / back ms", "1 / 2 / 3", ["1 / 2 / -"]),
            ("GPU work ms (shadow / G-buffer / lighting)", "6 (1 / 2 / 3)", ["6 (1 / 2 / NaN)"]),
            ("file bytes", "74.98M", ["-"]),
        ):
            base = table(column, baseline)
            stress.check_workloads(base, base)
            for value in invalid:
                with self.subTest(column=column, value=value), self.assertRaisesRegex(ValueError, "measurement"):
                    stress.check_workloads(base, table(column, value))

        frame = "frame ms (mean / most)"
        for label, cell, expected in (
            ("a client's sync with a 95232-face mesh", "most 12.32", 12.32),
            ("a vertex of the 95232-face mesh moved every frame", "15.03", 15.03),
            ("a client leaves mid-send", "most 2.73 over the next 30 frames", 2.73),
        ):
            self.assertEqual(stress.measurement([label, cell], 1, frame), expected)
        self.assertEqual(stress.measurement(["process working set now / peak (MB)", "917 / 918"], 1, "bytes"), 917)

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
