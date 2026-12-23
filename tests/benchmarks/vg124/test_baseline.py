# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the paired baseline without launching or timing a probe."""
import json
import sys
import tempfile
import unittest
from collections import Counter, defaultdict
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[3]))
from tools.vg124 import baseline

SCENES = ("empty", "no-group", "active", "dense")
BUILDS = ("base", "candidate")


def metrics(n):
    return dict(load_us=n, start_us=n + 1, update_us=n + 2, render_us=n + 3,
                sync_bytes=n + 4, peak_bytes=n + 6, retained_bytes=n + 5)


class BaselineTests(unittest.TestCase):
    def test_five_warmups_then_thirty_alternating_pairs(self):
        calls = Counter()
        order = defaultdict(list)

        def sample(build, scene):
            calls[build, scene] += 1
            order[scene].append(build)
            return metrics(calls[build, scene])

        rows = baseline.collect(sample)
        self.assertEqual(len(rows), 240)
        for scene in SCENES:
            pairs = list(zip(order[scene][::2], order[scene][1::2]))
            self.assertEqual(len(pairs), 35)
            for i, pair in enumerate(pairs):
                self.assertCountEqual(pair, BUILDS)
                if i:
                    self.assertEqual(pair, pairs[i - 1][::-1])
            for build in BUILDS:
                self.assertEqual(calls[build, scene], 35)
                actual = [(r["run"], r["load_us"]) for r in rows
                          if r["scene"] == scene and r["build"] == build]
                self.assertEqual(sorted(actual), [(i, i + 6) for i in range(30)])

    def test_median_and_nearest_rank_p95_per_scene_and_build(self):
        rows = []
        for i, build in enumerate(BUILDS):
            for j, scene in enumerate(SCENES):
                for run in range(30):
                    n = 1000 * i + 100 * j + (10000 if run == 29 else run + 1)
                    rows.append(dict(run=run, scene=scene, build=build, **metrics(n)))
        result = baseline.summarize(rows[::-1])
        for i, build in enumerate(BUILDS):
            for j, scene in enumerate(SCENES):
                for key, offset in metrics(1000 * i + 100 * j).items():
                    stats = result[build][scene][key]
                    self.assertEqual(stats["median"], offset + 15.5)
                    self.assertEqual(stats["p95"], offset + 29)

    def test_cli_records_protocol_and_matches_inputs(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            out = root / "output"
            files = ("case1-auto.scene", "case2-auto.scene")
            for name in (*files, *BUILDS, "runtime.dll"):
                (root / name).write_bytes(name.encode())
            hashes = {name: baseline.digest(root / name) for name in files}
            args = ["baseline.py", "--base", str(root / "base"), "--candidate", str(root / "candidate"),
                    "--runtime", tmp, "--fixtures", tmp, "--out", str(out), "--base-rev", "a" * 40,
                    "--candidate-rev", "b" * 40, "--compiler", "MSVC", "--flags", "/O2",
                    "--hardware", "synthetic", "--quiet-slot", "mock"]
            seen = Counter()

            def probe(exe, runtime, scratch, scene, source=None):
                if scene == "make-empty":
                    self.assertEqual(exe.name, "base")
                    (scratch / "empty.scene").write_bytes(b"empty")
                    return
                seen[exe.name, scene, source.name] += 1
                return metrics(1)

            with patch.object(sys, "argv", args), patch.object(baseline, "HASHES", hashes), \
                    patch.object(baseline, "invoke", probe):
                baseline.main()
            self.assertEqual(seen, Counter({(build, scene, name): 35 for build in BUILDS
                                            for scene, name in zip(SCENES, ("empty.scene", files[0], files[0], files[1]))}))
            report = json.loads((out / "baseline.json").read_text(encoding="utf8"))
            self.assertEqual(report["schema"], 1)
            self.assertEqual(len(report["rows"]), 240)
            meta = report["metadata"]
            for key, expected in dict(warmups=5, repeats=30, hz=60, steps=96, warmup_steps=24,
                                      compiler="MSVC", flags="/O2", hardware="synthetic", runtime=tmp,
                                      quiet_slot="mock").items():
                self.assertEqual(meta[key], expected)
            self.assertEqual(meta["hashes"]["dlls"]["runtime.dll"], baseline.digest(root / "runtime.dll"))

    def test_malformed_samples_abort_collection(self):
        for bad in ({}, dict(metrics(1), load_us=float("nan")),
                    dict(metrics(1), start_us=float("inf")), dict(metrics(1), render_us=-1),
                    dict(metrics(1), update_us=True), dict(metrics(1), sync_bytes=1.5)):
            with self.subTest(bad=bad), self.assertRaises((ValueError, RuntimeError)):
                baseline.collect(lambda build, scene: bad)

    def test_failed_probe_stops_collection(self):
        def fail(build, scene):
            raise RuntimeError("failed contact check")

        with self.assertRaises(RuntimeError):
            baseline.collect(fail)

    def test_missing_or_changed_fixtures_are_rejected_and_preserved(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            with self.assertRaises((OSError, ValueError, RuntimeError)):
                baseline.fixtures(root)
            self.assertEqual(list(root.iterdir()), [])
            for name in ("case1-auto.scene", "case2-auto.scene"):
                (root / name).write_bytes(b"blendity_scene 1\n")
            with self.assertRaises((OSError, ValueError, RuntimeError)):
                baseline.fixtures(root)
            self.assertEqual(sorted(f.read_bytes() for f in root.iterdir()),
                             [b"blendity_scene 1\n"] * 2)


if __name__ == "__main__":
    unittest.main()
