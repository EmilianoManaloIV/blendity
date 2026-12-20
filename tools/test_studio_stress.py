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

    def make(self, name, names, text):
        folder = self.root / name
        project = folder / "temp/blendity_stress/project"
        project.mkdir(parents=True)
        stress.save(folder / "exit.json", dict(argv=stress.command(folder, self.plan), exit=0,
                    sha256=self.plan["sha256"], source=self.plan["source"], project=str(project)))
        (folder / "run.log").write_text("".join(f"[stress] {n} {mark} at 1.0 s\n"
                    for n in names for mark in ("started", "done")))
        for filename in ("latest.md", "report_0000.md"):
            (folder / filename).write_text("# Blendity stress test report\nMode: full  \n" + text +
                                          "\n---\nTotal run time: 2.0 s\n")
        (folder / "report_0000.csv").write_text("section,values...\nTiles,Draw,10\n")
        return folder

    def test_registry_includes_named_windows_and_rejects_unknown_syntax(self):
        names = stress.registry(stress.SOURCE.read_text(encoding="utf-8"))
        self.assertTrue({"present", "gpu_raster", "windows", "asset_windows", "posing"} <= set(names))
        for text in ("", 'T tests[] = {{"x", f},{"x", g}};', 'T tests[] = {{"x", f},NEW_SECTION};'):
            with self.assertRaises(ValueError):
                stress.registry(text)

    def test_overlap_deduplicated_and_ranked_in_milliseconds(self):
        tiles = "## Tiles\n| Item | ms |\n|---|---|\n| Draw | 10 |\n"
        self.make("raster_tiles", ["raster_tiles"], tiles)
        self.make("raster", self.plan["sections"], tiles + "## Main\n| Item | total s |\n|---|---|\n| Load | 1 |\n")
        report = stress.audit(self.root, self.plan, self.baseline)
        self.assertFalse(report["incomplete"])
        self.assertEqual([r["ms"] for r in report["slow_rows"]], [1000, 10])
        self.assertEqual(len(report["findings"]), 1)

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
