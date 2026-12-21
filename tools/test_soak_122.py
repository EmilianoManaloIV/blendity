# SPDX-License-Identifier: GPL-2.0-or-later
"""Synthetic receipts only. No native launches or performance runs."""
import argparse
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import soak_122 as soak

GOOD = """0908 cycle 1 completed
0908 cycle 2 completed
[ ok ] 0908: dense edit, paint (7200001 ms)
30 checks, 0 failed
"""


NATIVE = """[ ok ] 0908: both Scene views follow a layered hand pose (0 ms)
0908 cycle 1 completed
[ ok ] 0908: dense edit, paint (0 ms)
30 checks, 0 failed
"""


class SoakTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        self.exe = self.root / "fake"
        self.exe.write_text("fixture")
        self.plan = dict(phase="soak", groups="editor", timeout_seconds=10800,
                         exe=str(self.exe), sha256=soak.stress.digest(self.exe))

    def test_native_checks_and_cycle_sequence(self):
        self.assertEqual(soak.check_native(GOOD, 7201, True)["cycles"], 2)
        for log in (GOOD.replace("30 checks", "0 checks"), GOOD.replace("0 failed", "1 failed"),
                    GOOD.replace("cycle 2", "cycle 3"), GOOD.replace("7200001", "7199999"),
                    GOOD.replace("0908:", "other:"), "runtime error: overflow\n" + GOOD):
            with self.assertRaises(ValueError):
                soak.check_native(log, 7201, True)
        with self.assertRaises(ValueError):
            soak.check_native(GOOD, 7199, True)

    def test_required_workflows_and_matching_duration(self):
        self.assertEqual(soak.check_native(NATIVE, 1, False)["checks"], 30)
        for wrong in (NATIVE.replace("dense edit,", "other"), NATIVE.replace("both Scene views", "other"),
                      NATIVE.replace("cycle 1", "cycle 2"), NATIVE.replace("(0 ms)", "(750 ms)")):
            with self.assertRaises(ValueError):
                soak.check_native(wrong, 1, False)
        for wrong in (GOOD.replace("dense edit,", "both Scene views"), GOOD.replace("7200001", "7300000"),
                      GOOD.replace("dense edit,", "unrelated")):
            with self.assertRaises(ValueError):
                soak.check_native(wrong, 7201, True)

    def test_timeout_and_missing_memory(self):
        with patch.object(soak.subprocess, "Popen") as start, patch.object(soak, "memory", return_value=(None, 0)):
            child = start.return_value.__enter__.return_value
            child.poll.return_value = None
            child.returncode = 0
            row = {}
            with patch.object(soak.time, "monotonic", side_effect=[0, 10801, 10802]):
                with self.assertRaisesRegex(ValueError, "timeout"):
                    soak.collect(self.root / "timeout", self.plan, row)
            child.kill.assert_called_once()
            child.poll.return_value = 0
            start.side_effect = lambda *args, **kw: (kw["stdout"].write(GOOD.encode()), start.return_value)[1]
            with patch.object(soak.time, "monotonic", side_effect=[0, 7201]):
                soak.collect(self.root / "no-memory", self.plan, row)
            self.assertEqual(row["peak_bytes"], 0)
            self.assertEqual(row["status"], "review")

    def test_invalid_group_and_thread_options(self):
        base = ["soak_122.py", "native", str(self.root), str(self.exe), "--configuration", "host", "--review", "log"]
        for flags in (["--groups", "editor,modeling"], ["--groups", "editor,animation,modeling", "--threads", "4"]):
            with patch("sys.argv", base + flags), patch("sys.stderr"), self.assertRaises(SystemExit) as error:
                soak.main()
            self.assertEqual(error.exception.code, 2)

    def test_stale_binary_and_output_rejected(self):
        with self.assertRaises(FileExistsError):
            soak.collect(self.root, self.plan, {})
        self.exe.write_text("replacement")
        with self.assertRaisesRegex(ValueError, "binary changed"):
            soak.collect(self.root / "soak", self.plan, {})

    def test_crash_hang_and_success_receipts(self):
        for code, timed_out, expected in ((-1, False, "crash"), (1, True, "hang"), (0, False, "")):
            def launch(folder, argv, enabled, timeout, row):
                self.assertTrue(enabled)
                self.assertEqual(argv[1:], ["--group", "editor"])
                (folder / "run.log").write_text(GOOD)
                (folder / "memory.csv").write_text("fixture")
                row.update(exit=code, timeout=timed_out, elapsed_seconds=7201, peak_bytes=100)

            row = {}
            with patch.object(soak, "launch", launch):
                if expected:
                    with self.assertRaisesRegex(ValueError, expected):
                        soak.collect(self.root / expected, self.plan, row)
                else:
                    soak.collect(self.root / "success", self.plan, row)
                    self.assertEqual(row["status"], "complete")

    def test_failed_sweep_keeps_all_sections(self):
        (self.root / "plan.json").write_text(json.dumps(self.plan))
        args = argparse.Namespace(root=self.root, phase="stress", groups=None, timeout=900,
                                  skip={"present": "no display"})
        with patch.object(soak.stress, "prepare"), patch.object(soak, "collect", side_effect=ValueError("timeout")):
            self.assertEqual(soak.run(args), 1)
        rows = json.loads((self.root / "summary.json").read_text())["runs"]
        self.assertEqual(list(rows), soak.stress.registry(soak.stress.SOURCE.read_text(encoding="utf-8")))
        self.assertEqual(rows["present"]["status"], "skipped")
        self.assertIn("pending", {r["status"] for r in rows.values()})

    def test_source_fixture_omissions_fail_even_with_successful_summary(self):
        for message in ("(not run from the source folder: the recording isn't compared)",
                        "(not run from the source folder)", "(no tests/fixtures/liltoon: the renders not compared)"):
            with self.assertRaisesRegex(ValueError, "source fixture"):
                soak.check_native(message + "\n" + GOOD, 1, False)

    def test_group_cwd_and_livelink_evidence(self):
        for phase in ("native", "sanitizer"):
            plan = dict(self.plan, phase=phase, groups="editor,animation,modeling,livelink")
            folder = self.root / phase
            row = {}
            with patch.object(soak.subprocess, "Popen") as start, patch.object(soak, "memory", return_value=(1, 2)):
                child = start.return_value.__enter__.return_value
                child.poll.return_value = child.returncode = 0
                start.side_effect = lambda *args, **kw: (kw["stdout"].write(NATIVE.encode()), start.return_value)[1]
                with self.assertRaisesRegex(ValueError, "LiveLink recording"):
                    soak.collect(folder, plan, row)
                self.assertEqual(start.call_args.kwargs["cwd"], soak.stress.ROOT)
                self.assertEqual(start.call_args.kwargs["env"]["BLENDITY_TRASH"], str(folder / "trash"))
                self.assertEqual(len(row["livelink_sha256"]), 64)

    def test_exact_selector_and_reject_mixed_receipts(self):
        plan = dict(self.plan, phase="stress", threads=4, source="0" * 40)
        for name, extra in (("textures", "procedural_textures"), ("raster", "splat_raster"),
                            ("blockout", "blockout_join")):
            with patch.object(soak.subprocess, "Popen") as start, patch.object(soak, "memory", return_value=(1, 2)), \
                    patch.object(soak.stress, "inspect", return_value={"executed": [extra, name]}):
                child = start.return_value.__enter__.return_value
                child.poll.return_value = child.returncode = 0
                with self.assertRaisesRegex(ValueError, "exactly one stress section"):
                    soak.collect(self.root / name, plan, {})
                self.assertEqual(start.call_args.args[0][1:3], ["--only", name])
                self.assertEqual(start.call_args.kwargs["env"]["BLENDITY_STRESS_EXACT"], "1")
                self.assertEqual(start.call_args.kwargs["cwd"], self.root / name)

    def test_launch_isolates_project_and_sets_filter(self):
        with patch.object(soak.subprocess, "Popen") as start, patch.object(soak, "memory", return_value=(1, 2)):
            child = start.return_value.__enter__.return_value
            child.poll.side_effect = [None, 0]
            child.returncode = 0
            row = {}
            soak.launch(self.root, ["fixture"], True, 9000, row)
            env = start.call_args.kwargs["env"]
            self.assertEqual(env["BLENDITY_TEST_FILTER"], "0908:")
            self.assertEqual(env["BLENDITY_SOAK_SECONDS"], "7200")
            for key in ("TEMP", "BLENDITY_PROJECT", "BLENDITY_TRASH", "BLENDITY_PREFS_DIR"):
                self.assertEqual(Path(env[key]).parent, self.root)
            self.assertEqual(row["peak_bytes"], 2)

    def test_worst_wait_ignores_budget(self):
        path = self.root / "latest.md"
        path.write_text("## View\n| case | ms | budget ms |\n|---|---|---|\n| Draw | 14 | 30 |\n")
        self.assertEqual(soak.worst_wait(path), (14, "View", "Draw", "ms"))


if __name__ == "__main__":
    unittest.main()
