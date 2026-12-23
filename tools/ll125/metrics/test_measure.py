"""Synthetic tests. Run py -B -m unittest discover -s tools/ll125/metrics."""
import json
from pathlib import Path
import subprocess
import sys
import unittest
from unittest.mock import patch

import measure


def sample(side, pair, scenario="room_transform"):
    context = dict(hardware="host", scene="room", cache="warm", path="move",
                   input="sha256-fixture", scenario=scenario)
    if scenario == "heavy":
        context["limits"] = dict(cpu_bytes=100, gpu_bytes=70, queue_bytes=48, queue_depth=2)
    if scenario == "dirty":
        context["dirty_page"] = "A"
    apps = {}
    for name in ("Unity", "Godot"):
        latency = 20 * (pair or 100)
        apps[name] = dict(profile=name, cpu_bytes=100, gpu_bytes=70, queue_bytes=48, queue_depth=2,
                          captures=0, cpu_pct=10, bake_ms=0, input_ns=99,
                          visible_ns=99 + latency * 1000000, frames_ms=[15, 50],
                          picture_preserved=True, cancel_ok=True,
                          pages=["A"] if scenario == "dirty" else [],
                          streams=dict(geometry=0, image=0, lightmap=25 if scenario == "dirty" else 0))
    return dict(context=context, apps=apps, revision=side)


def invoke(*options):
    return subprocess.run([sys.executable, "-B", measure.__file__, "--synthetic",
                           *options, "--", sys.executable, "-B", str(Path(__file__).resolve()),
                           "fixture"], capture_output=True, text=True, timeout=30)


def capture(scenario, mutate=None, pairs=5):
    def driver(command, input, **kwargs):
        request = json.loads(input)
        row = sample(**request, scenario=scenario)
        if mutate and request["side"] == "candidate" and request["pair"]:
            mutate(row)
        return subprocess.CompletedProcess(command, 0, stdout=json.dumps(row).encode())

    with patch.object(measure.subprocess, "run", driver):
        return measure.collect(["fixture"], pairs, True)


class Performance(unittest.TestCase):
    def test_observations_keep_peaks_and_sum_chunks(self):
        from capture import Capture

        event = Capture("URP", ["transform"])
        event.mark("input", 101)
        event.peak(10, 40, 3, 48)
        event.peak(20, 30, 1, 32)
        event.sent("transform", 70)
        event.sent("transform", 20)
        event.mark("visible", 401)
        with self.assertRaises(ValueError):
            event.mark("visible", 501)
        with self.assertRaises(ValueError):
            event.sent("transform", -1)
        with self.assertRaises(ValueError):
            event.finish(1, 0)
        result = event.finish(50, 200)
        self.assertEqual(result["streams"]["transform"], 90)
        self.assertEqual(result["visible_ns"] - result["input_ns"], 300)
        self.assertEqual((result["cpu_bytes"], result["gpu_bytes"], result["queue_depth"]),
                         (20, 40, 3))
        self.assertEqual(result["queue_bytes"], 48)
        self.assertEqual(result["cpu_pct"], 25)

    def test_synthetic_driver_cannot_supply_live_evidence(self):
        def fixture(command, input, **kwargs):
            row = sample(**json.loads(input))
            row["synthetic"] = True
            return subprocess.CompletedProcess(command, 0, stdout=json.dumps(row).encode())

        with patch.object(measure.subprocess, "run", fixture):
            with self.assertRaisesRegex(ValueError, "synthetic"):
                measure.collect(["fixture"], 5, False)

    def test_exclusive_slot_and_recovery(self):
        self.assertEqual(invoke("--pairs", "4").returncode, 2)
        with measure.socket.socket() as lock:
            lock.bind(("127.0.0.1", 49128))
            blocked = invoke()
            self.assertEqual(blocked.returncode, 2)
            self.assertIn("slot", blocked.stderr)
            self.assertEqual(blocked.stdout, "")
        completed = invoke()
        self.assertEqual(completed.returncode, 0, completed.stderr)
        report = json.loads(completed.stdout)
        self.assertTrue(report["synthetic"])
        self.assertEqual(report["revisions"], dict(candidate="candidate", baseline="baseline"))
        self.assertCountEqual([(r["side"], r["pair"]) for r in report["raw"]],
                              [(s, i) for i in range(6) for s in ("baseline", "candidate")])
        self.assertEqual(report["apps"]["Unity"]["summary"]["candidate"]["visible_ms"],
                         dict(median=60, p95=100, max=100))

    def test_mismatches_and_invalid_data_block_comparison(self):
        for change in [lambda r: r.update(revision="other"),
                       lambda r: r["apps"].pop("Unity"),
                       lambda r: r["apps"]["Unity"].update(profile="HDRP"),
                       lambda r: r["apps"]["Godot"].update(frames_ms=[]),
                       lambda r: r["apps"]["Godot"].update(frames_ms=[float("nan")]),
                       lambda r: r["apps"]["Godot"].update(visible_ns=98),
                       lambda r: r["apps"]["Unity"].pop("gpu_bytes"),
                       lambda r: r["apps"]["Godot"]["streams"].pop("image"),
                       lambda r: r["apps"]["Unity"]["streams"].update(image=-1),
                       lambda r: r["apps"]["Unity"]["streams"].update(extra=0),
                       lambda r: r["context"].update(cache="cold"),
                       lambda r: r["context"].update(input="other"),
                       lambda r: r["context"].update(hardware="another")]:
            with self.subTest(change=change), self.assertRaises(ValueError):
                capture("custom", change)

    def test_nearest_rank_and_resource_totals(self):
        def change(row):
            row["apps"]["Unity"].update(frames_ms=[51, 700, 50], bake_ms=10)
        app = capture("dirty", change, 20)["apps"]["Unity"]
        summary = app["summary"]["candidate"]
        self.assertEqual(summary["visible_ms"], dict(median=210, p95=380, max=400))
        for key, value in dict(stalls=2, worst_frame_ms=700, cpu_bytes=100,
                               gpu_bytes=70, cpu_pct=10, queue_bytes=48, queue_depth=2, total_bytes=25,
                               bake_ms=10, page_count=1, **{"bytes/lightmap": 25}).items():
            self.assertEqual(summary[key]["median"], value)
        self.assertEqual(app["change"]["bake_ms"]["median"], 10)

    def test_only_offending_receiver_is_flagged(self):
        for scenario, change in [
            ("idle", dict(cpu_pct=10.51)), ("idle", dict(captures=1)),
            ("idle", dict(bake_ms=1)), ("heavy", dict(cancel_ok=False)),
            ("heavy", dict(picture_preserved=False)), ("heavy", dict(queue_depth=3)),
            ("heavy", dict(queue_bytes=49)),
            ("heavy", dict(gpu_bytes=71)), ("heavy", dict(cpu_bytes=101)),
            ("heavy", dict(frames_ms=[50.01])), ("room_transform", dict(visible_ns=100000100)),
            ("transform", dict(streams=dict(geometry=1, image=0, lightmap=0))),
            ("reuse", dict(pages=["A"], streams=dict(geometry=0, image=0, lightmap=1))),
            ("dirty", dict(pages=["B"])),
            ("dirty", dict(streams=dict(geometry=1, image=0, lightmap=25))),
        ]:
            with self.subTest(scenario=scenario, change=change):
                apps = capture(scenario, lambda r: r["apps"]["Godot"].update(change))["apps"]
                self.assertTrue(apps["Godot"]["violations"])
                self.assertFalse(apps["Unity"]["violations"])


if __name__ == "__main__":
    if sys.argv[1:] == ["fixture"]:
        print(json.dumps(sample(**json.load(sys.stdin))))
    else:
        unittest.main()
