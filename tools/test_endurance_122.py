# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline checks using synthetic soak receipts only."""
from contextlib import redirect_stderr, redirect_stdout
import hashlib
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

import endurance_122 as e


class EnduranceTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.folder = self.root / "soak"
        self.folder.mkdir()
        self.plan = dict(source="a" * 40, sha256="b" * 64, configuration="Release",
                         phase="soak", groups="editor", soak_seconds=7200, exe="fixture",
                         system="Windows-11", review="synthetic", timeout_seconds=10800)
        self.row = dict(status="complete", timeout=False, exit=0, review_lines=[],
                        elapsed_seconds=7250, peak_bytes=300000, cycles=201, checks=6402,
                        test_ms=7200000, argv=["fixture", "--group", "editor"])
        self.cycles = [f"0908 cycle {n} completed\n" for n in range(1, 202)]
        self.records = {1: 7, 100: 205, 200: 405}
        self.summary = ("[ ok ] 0908: dense edit, paint (7200000 ms)\n"
                        "6402 checks, 0 failed\n")
        self.log = "".join(line + (f"0908 retained log entries {self.records[n]}\n"
                                   if n in self.records else "")
                           for n, line in enumerate(self.cycles, 1)) + self.summary
        self.header = "elapsed_seconds,rss_bytes,peak_bytes\n"
        self.samples = [f"{t:.3f},{100000 + t},200000\n" for t in range(0, 7251, 5)]
        self.memory = self.header + "".join(self.samples)

    def receipt(self, *, plan=None, row=None, memory=None, log=None):
        # Rehash malformed inputs so validation reaches the relevant parser.
        build = dict(self.plan, **(plan or {}))
        run = self.row.copy()
        for key, name, content in (("log_sha256", "run.log", self.log if log is None else log),
                                   ("memory_sha256", "memory.csv", self.memory if memory is None else memory)):
            data = content.replace("\n", "\r\n").encode()
            (self.folder / name).write_bytes(data)
            run[key] = hashlib.sha256(data).hexdigest()
        run.update(row or {})
        (self.root / "plan.json").write_text(json.dumps(build), encoding="utf-8")
        report = dict(plan=build, runs=dict(soak=run), skipped={})
        (self.root / "summary.json").write_text(json.dumps(report), encoding="utf-8")

    def test_overrun_boundaries_medians_and_postexit_peak(self):
        self.receipt()
        report = e.analyze(self.root)
        self.assertEqual(report["warnings"], [])
        self.assertEqual(report["max_gap_seconds"], 5)
        self.assertEqual(report["peak_bytes"], 300000)
        self.assertEqual(report["first_bytes"], 100297.5)
        self.assertEqual(report["last_bytes"], 106950)
        self.assertEqual(report["delta_bytes"], 6652.5)
        self.assertEqual(report["log_entries"], [dict(cycle=n, entries=v) for n, v in self.records.items()])
        windows = report["windows"]
        self.assertEqual([w["samples"] for w in windows], [120] + [121] * 11)
        self.assertEqual([w["median_bytes"] for w in windows[1:-1]],
                         [100900 + i * 605 for i in range(10)])

    def test_exact_duration_and_decreasing_residency(self):
        memory = self.header + "".join(f"{t:.3f},{100000 - t},200000\n" for t in range(0, 7200, 5))
        self.receipt(row=dict(elapsed_seconds=7200), memory=memory)
        report = e.analyze(self.root)
        self.assertEqual(report["delta_bytes"], -6600)
        self.assertEqual([w["samples"] for w in report["windows"]], [120] * 12)
        self.assertEqual(report["warnings"], [])

    def test_legacy_and_cli_status(self):
        with patch.object(sys, "argv", ["endurance_122.py", str(self.root)]):
            self.receipt()
            with redirect_stdout(io.StringIO()):
                self.assertEqual(e.main(), 0)
            self.receipt(log="".join(self.cycles) + self.summary)
            with redirect_stdout(io.StringIO()) as out:
                self.assertEqual(e.main(), 2)
            report = json.loads(out.getvalue())
            self.assertEqual(report["log_entries"], [])
            self.assertIn("log", " ".join(report["warnings"]).lower())
            (self.folder / "run.log").unlink()
            with redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as error:
                e.main()
            self.assertEqual(error.exception.code, 1)

    def test_sparse_samples_including_boundaries(self):
        for samples in (self.samples[2:], self.samples[:-2], self.samples[:5] + self.samples[6:]):
            self.receipt(memory=self.header + "".join(samples))
            report = e.analyze(self.root)
            self.assertEqual(report["max_gap_seconds"], 10)
            self.assertTrue(report["warnings"])
        self.receipt(memory=self.header + "".join(self.samples[:120] + self.samples[241:]))
        self.assertRaises(ValueError, e.analyze, self.root)

    def test_unbound_inputs(self):
        for name in ("run.log", "memory.csv"):
            self.receipt()
            path = self.folder / name
            path.write_bytes(path.read_bytes().replace(b"\r\n", b"\n"))
            self.assertRaises(ValueError, e.analyze, self.root)
        self.receipt()
        (self.root / "plan.json").write_text(json.dumps(dict(self.plan, source="c" * 40)), encoding="utf-8")
        self.assertRaises(ValueError, e.analyze, self.root)

    def test_timeout_bounds_sampling_but_not_final_wait(self):
        self.receipt(plan=dict(timeout_seconds=7249))
        self.assertRaises(ValueError, e.analyze, self.root)
        self.receipt(plan=dict(timeout_seconds=7249), memory=self.header + "".join(self.samples[:-1]))
        self.assertEqual(e.analyze(self.root)["max_gap_seconds"], 5)

    def test_invalid_plan_and_run(self):
        for key, value in (("phase", "native"), ("groups", "animation"), ("soak_seconds", 7199),
                           ("system", " "), ("review", ""), ("exe", "different"),
                           ("source", "a" * 39), ("source", "g" * 40), ("sha256", "z" * 64),
                           ("sha256", "b" * 63), ("configuration", " ")):
            with self.subTest(key=key, value=value):
                self.receipt(plan={key: value})
                self.assertRaises(ValueError, e.analyze, self.root)
        for key, value in (("status", "review"), ("timeout", True), ("exit", 1), ("exit", False),
                           ("argv", ["fixture", "--group", "animation"]),
                           ("review_lines", ["warning"]), ("elapsed_seconds", 7199),
                           ("elapsed_seconds", float("inf")), ("peak_bytes", 199999),
                           ("cycles", 200), ("checks", 6401), ("test_ms", 7200001)):
            with self.subTest(key=key, value=value):
                self.receipt(row={key: value})
                self.assertRaises(ValueError, e.analyze, self.root)

    def test_extra_run_and_skipped_phase(self):
        for key in ("runs", "skipped"):
            self.receipt()
            path = self.root / "summary.json"
            report = json.loads(path.read_text(encoding="utf-8"))
            report[key]["native"] = self.row if key == "runs" else "skipped"
            path.write_text(json.dumps(report), encoding="utf-8")
            self.assertRaises(ValueError, e.analyze, self.root)

    def test_linux_peak_must_be_sampled(self):
        linux = dict(system="Linux-6.8.0-x86_64")
        self.receipt(plan=linux, row=dict(peak_bytes=200000))
        self.assertEqual(e.analyze(self.root)["peak_bytes"], 200000)
        self.receipt(plan=linux)
        self.assertRaises(ValueError, e.analyze, self.root)

    def test_invalid_native_or_retained_records(self):
        marker = "0908 retained log entries 205\n"
        for old, new in ((marker, ""), (marker, marker * 2), (marker, "0908 retained log entries -1\n"),
                         (marker, "0908 retained log entries 6\n"),
                         (self.cycles[99] + marker, marker + self.cycles[99]),
                         ("cycle 2 completed", "cycle 3 completed"), ("0 failed", "1 failed"),
                         (self.summary, self.summary * 2), (self.summary, "runtime error: fault\n" + self.summary)):
            with self.subTest(replacement=new):
                self.receipt(log=self.log.replace(old, new))
                self.assertRaises(ValueError, e.analyze, self.root)

    def test_invalid_memory(self):
        self.receipt(memory=self.memory.replace("rss_bytes", "rss"))
        self.assertRaises(ValueError, e.analyze, self.root)
        for line in ("", "5,1", "5,1,200000,2", "-1,1,200000", "nan,1,200000", "0,1,200000",
                     "11,1,200000", "5,0,200000", "5,-1,200000", "5,1.5,200000", "5,200001,200000",
                     "5,1,199999", "5,1,300001"):
            with self.subTest(line=line):
                self.receipt(memory=self.memory.replace(self.samples[1], line + "\n"))
                self.assertRaises(ValueError, e.analyze, self.root)
        self.receipt(memory=self.memory + "7250.001,1,200000\n")
        self.assertRaises(ValueError, e.analyze, self.root)


if __name__ == "__main__":
    unittest.main()
