"""Run directly. Supply RUN ORIGINALS to also check isolated historical copies."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

import capture

RUN = ORIGINALS = None


class Baseline(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory(dir=capture.HERE)
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)

    def record(self, size=5, **changes):
        samples = list(range(size, 0, -1))
        data = dict(host="test", hardware="test cpu", engine="unity", engine_version="2022",
                    renderer="URP", settings="1080p", script="walk", slot="synthetic",
                    cache="cold", warmed_up=True, isolated=True, case="northlight",
                    sha256="cb2f24325733761f77b7bde37eda7680eceb5bf55564ea6e774946f7003b1778",
                    reference="439a18a37aaf1b1869e652c4be4fb89f9c56d363",
                    binary="cc34008650291e4090d3003f6c261ccb884493956179266f8faac9ef85b2c792",
                    frame_ms=samples, visible_ms=samples, bake_ms=samples, cpu_bytes=samples,
                    gpu_bytes=samples, queue_depth=samples, stream_bytes={"mesh": samples})
        data.update(changes)
        self.path = self.root / "timings.json"
        self.path.write_text(json.dumps(data), encoding="utf-8")
        return data

    def test_raw_and_summary_survive_reload(self):
        for size, cache, median, p95 in [(5, "cold", 3, 5), (20, "warm", 10.5, 19)]:
            data = self.record(size, cache=cache)
            result = capture.timings(self.path, capture.scenes())
            saved = self.root / "saved.json"
            saved.write_text(json.dumps(result), encoding="utf-8")
            actual = json.loads(saved.read_bytes())
            self.assertEqual(actual["raw"], data)
            self.assertEqual(actual["statistics"]["frame_ms"],
                             dict(median=median, p95=p95, worst=size))

    def test_bad_measurements_never_count(self):
        for change in [dict(size=4), dict(isolated=False), dict(warmed_up=False),
                       dict(settings=" "), dict(renderer=""), dict(cache="combined"),
                       dict(sha256="0"*64), dict(binary="1"*64), dict(reference="2"*40),
                       dict(frame_ms=[float("nan")]*5), dict(frame_ms=[True]*5),
                       dict(stream_bytes={"mesh": [-1]*5}), dict(queue_depth=[1]*6)]:
            with self.subTest(change=change):
                self.record(**change)
                with self.assertRaises(ValueError):
                    capture.timings(self.path, capture.scenes())

    def cli(self, expected, originals):
        process = subprocess.run([sys.executable, "-B", capture.HERE / "capture.py",
                                  self.root, originals], capture_output=True)
        self.assertEqual(process.returncode, expected, process.stderr)
        report = json.loads(process.stdout)
        self.assertEqual(report["timings"]["status"], "unavailable")
        return report

    def test_missing_sources_and_abandoned_job(self):
        report = self.cli(1, self.root)
        self.assertEqual(report["historical"]["status"], "unavailable")
        events = report["context"]["prior_events"]
        self.assertTrue(any(e["kind"] == "product" for e in events))
        self.assertTrue(any(e["kind"] == "abandoned" and "macOS" in e["case"] for e in events))
        self.assertEqual(report["scenes"]["mixed"], report["scenes"]["mansion"])

    def test_retained_exports_reject_drift_and_recover(self):
        if RUN is None:
            self.skipTest("supply RUN ORIGINALS for historical exports")
        for path in RUN.glob("*.*.json"):
            shutil.copyfile(path, self.root / path.name)
        original = self.cli(0, ORIGINALS)
        rows = original["historical"]["results"]
        self.assertEqual(len(rows), 20)
        for key, row in rows.items():
            self.assertEqual(row["status"], "live")
            self.assertEqual(row["coverage"], "metadata" if key.startswith("blender.") else "runtime")
        path = self.root / "unity.northlight.json"
        raw = path.read_bytes()
        path.unlink()
        for content, status in [(None, "unavailable"), (raw + b" ", "failed"),
                                (json.dumps(dict(json.loads(raw), mode="replay")).encode(), "replay")]:
            if content:
                path.write_bytes(content)
            report = self.cli(1, ORIGINALS)["historical"]
            self.assertFalse(report["complete"])
            self.assertEqual(report["results"]["unity.northlight"]["status"], status)
        path.write_bytes(raw)
        self.assertEqual(self.cli(0, ORIGINALS), original)


if __name__ == "__main__":
    if len(sys.argv) == 3:
        RUN, ORIGINALS = map(Path, sys.argv[1:])
        del sys.argv[1:]
    unittest.main()
