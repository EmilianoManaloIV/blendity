# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline checks only. No app launches or stopwatch reads."""
import copy
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.ll125.metrics.capture import Capture
from tools.verification import budgets127 as budgets
sys.path.pop(0)


def fixture():
    context = dict(hardware="test PC", os="Windows", driver="test driver", engine="Unity test",
                   settings="fixed", executable="Blendity.exe", cache="cold",
                   room_sha256=budgets.ROOM, workload="wall-1")
    builds = dict(baseline=dict(editor_sha256=budgets.BASELINE["Blendity.exe"], bridge_sha256="a"*64),
                  candidate=dict(editor_sha256="b"*64, bridge_sha256="c"*64))
    plan = dict(agreement="offline test", context=context, builds=builds,
                limits=dict.fromkeys(budgets.METRICS, 10000))
    runs = []
    for side, build in builds.items():
        for pair in range(1, 6):
            ready = 1_000_000 * pair
            idle = ready + 10_000_000_000
            updates = []
            for i in range(10):
                edit = Capture("test", streams=("bindings",))
                start = idle + i * 100_000_000
                edit.mark("input", start)
                edit.sent("geometry", 7)
                edit.sent("bindings", 3)
                edit.mark("visible", start + (i + 1 + int(side == "candidate")) * 1_000_000)
                updates.append(edit.data)
            runs.append(dict(context=context, agreement=plan["agreement"], side=side, build=build,
                             pair=pair, run_id=f"{side}-{pair}", launch_ns=0, ready_ns=ready,
                             idle_ns=idle, idle_bytes=500, updates=updates,
                             before=dict(cache_bytes=180, meshes=3, materials=2, textures=4),
                             after=dict(cache_bytes=150, meshes=4, materials=2, textures=4)))
    return plan, copy.deepcopy(runs)


def blender_fixture():
    plan, runs = fixture()
    for item in [plan, *runs]:
        item["context"]["engine"] = "blender 1"
    for row in runs:
        for index, edit in enumerate(row["updates"], 1):
            edit["evidence"] = dict(verified=True, wire_complete=True,
                                    token=f"{row['run_id']}-{index}", revision=index + 1)
        for endpoint, stage, revision in ((row["before"], 0, 1), (row["after"], 11, 11)):
            embedded = dict(index_utf8_bytes=endpoint["cache_bytes"], index_sha256=("a" if stage else "b")*64,
                            catalog_pins=4, recovery_meshes=1, vertices=8, edges=12, polygons=6, loops=24)
            endpoint.update(cache_metric=budgets.BLENDER_METRIC, recovery=dict(
                run_id=row["run_id"], verified=True, storage="embedded_blender_catalog",
                stage=stage, revision=revision, embedded=embedded, disk_cache_bytes=None))
    return plan, runs


class RoomMeasurements(unittest.TestCase):
    def test_logical_catalog_growth_uses_the_existing_ceiling(self):
        plan, runs = blender_fixture()
        plan["limits"]["cache_growth_bytes"] = 64 << 20
        after = runs[-1]["after"]
        for extra in (0, 1):
            size = runs[-1]["before"]["cache_bytes"] + (64 << 20) + extra
            after["cache_bytes"] = after["recovery"]["embedded"]["index_utf8_bytes"] = size
            result = budgets.report(plan, runs)
            self.assertEqual(result["cache_metric"], "blender_catalog_index_utf8_bytes")
            self.assertEqual(result["summary"]["baseline"]["cache_growth_bytes"]["median"], -30)
            self.assertEqual(len(result["violations"]), extra)

    def test_both_blender_pins_require_matching_verified_endpoint_evidence(self):
        for index in (0, -1):
            for key in ("before", "after"):
                for change in (
                    lambda e: e.pop("cache_metric"),
                    lambda e: e.update(cache_metric=budgets.DISK_METRIC),
                    lambda e: e.update(cache_bytes=0),
                    lambda e: e["recovery"].update(disk_cache_bytes=0),
                    lambda e: e["recovery"].update(run_id="foreign"),
                    lambda e: e["recovery"].update(verified=False),
                    lambda e: e["recovery"].update(stage=3),
                    lambda e: e["recovery"].update(revision=2),
                    lambda e: e["recovery"].pop("embedded"),
                    lambda e: e["recovery"]["embedded"].update(index_sha256="short"),
                    lambda e: e["recovery"]["embedded"].update(index_utf8_bytes=0),
                    lambda e: e["recovery"]["embedded"].update(catalog_pins=False),
                ):
                    plan, runs = blender_fixture()
                    change(runs[index][key])
                    with self.subTest(index=index, endpoint=key, line=change.__code__.co_firstlineno):
                        with self.assertRaises((KeyError, ValueError)):
                            budgets.report(plan, runs)

    def test_disk_reports_cannot_take_embedded_observations(self):
        plan, runs = blender_fixture()
        for item in [plan, *runs]:
            item["context"]["engine"] = "unity 1"
        with self.assertRaisesRegex(ValueError, "mixed"):
            budgets.report(plan, runs)

    def test_cache_snapshot_is_read_only_and_rejects_missing_inputs(self):
        counts = dict(meshes=4, materials=3, textures=2)
        with tempfile.TemporaryDirectory() as root:
            cache = Path(root)
            self.assertEqual(budgets.inventory(cache, **counts)["cache_bytes"], 0)
            (cache / "wall").mkdir()
            payload = cache / "wall" / "backup"
            payload.write_bytes(b"saved")
            (cache / "index").write_bytes(b"ab")
            self.assertEqual(budgets.inventory(cache, **counts), dict(cache_bytes=7, **counts))
            self.assertEqual(payload.read_bytes(), b"saved")
            with self.assertRaises(ValueError):
                budgets.inventory(payload, **counts)
            with self.assertRaises(FileNotFoundError):
                budgets.inventory(cache / "missing", **counts)

    def test_restore_can_reuse_mesh_but_still_has_wire_traffic(self):
        plan, runs = fixture()
        streams = runs[0]["updates"][1]["streams"]
        streams["geometry"] = 0
        self.assertEqual(budgets.report(plan, runs)["trials"][0]["values"]["transfer_bytes"], [93])
        streams["bindings"] = 0
        with self.assertRaisesRegex(ValueError, "missing transfer"):
            budgets.report(plan, runs)

    def test_repeated_edits_and_inventory(self):
        plan, runs = fixture()
        result = budgets.report(plan, runs)
        self.assertEqual(result["violations"], [])
        old = result["summary"]["baseline"]
        self.assertEqual(old["startup_ms"]["median"], 3)
        self.assertEqual(old["idle_bytes"]["max"], 500)
        self.assertEqual(old["update_ms"], dict(median=5.5, p95=10, max=10))
        self.assertEqual(old["transfer_bytes"]["median"], 100)
        self.assertEqual(old["cache_growth_bytes"]["median"], -30)
        self.assertEqual(result["trials"][0]["values"]["meshes"], [3, 4])
        self.assertEqual(result["change"]["update_ms"]["p95"], 1)

    def test_baseline_can_be_archived_before_candidate(self):
        plan, runs = fixture()
        del plan["builds"]["candidate"]
        result = budgets.report(plan, runs[:5], True)
        self.assertNotIn("change", result)
        self.assertEqual(list(result["summary"]), ["baseline"])

    def test_bad_evidence_is_not_a_pass(self):
        for mutation in (
            lambda r: r.pop(),
            lambda r: r[0].update(synthetic=True),
            lambda r: r[0].update(run_id=r[1]["run_id"]),
            lambda r: r[0].update(pair=2),
            lambda r: r[0].update(agreement="other"),
            lambda r: r[0]["context"].update(hardware="other"),
            lambda r: r[0]["build"].update(editor_sha256="d"*64),
            lambda r: r[0].update(idle_bytes=True),
            lambda r: r[0].update(idle_ns=0),
            lambda r: r[0]["updates"].pop(),
            lambda r: r[0]["updates"][1].update(input_ns=1),
            lambda r: r[0]["updates"][1]["streams"].update(image=-1),
            lambda r: r[0]["updates"][1]["streams"].pop("geometry"),
            lambda r: r[0]["after"].pop("textures"),
        ):
            plan, runs = fixture()
            mutation(runs)
            with self.subTest(line=mutation.__code__.co_firstlineno):
                with self.assertRaises((KeyError, ValueError)):
                    budgets.report(plan, runs)

    def test_wrong_pins_even_when_observations_match(self):
        plan, runs = fixture()
        for context in [plan["context"], *(r["context"] for r in runs)]:
            context["room_sha256"] = "e"*64
        with self.assertRaisesRegex(ValueError, "C5"):
            budgets.report(plan, runs)
        plan, runs = fixture()
        plan["builds"]["baseline"]["editor_sha256"] = "0"*64
        with self.assertRaisesRegex(ValueError, "C1"):
            budgets.report(plan, runs)

    def test_exact_ceilings_and_one_extra_byte_or_asset(self):
        plan, runs = fixture()
        plan["limits"].update(startup_ms=5, idle_bytes=500, update_ms=11, transfer_bytes=100,
                              cache_growth_bytes=0, meshes=4, materials=2, textures=4)
        self.assertEqual(budgets.report(plan, runs)["violations"], [])
        run = runs[-1]
        run["before"]["textures"] += 1
        run["after"]["cache_bytes"] = run["before"]["cache_bytes"] + 1
        run["updates"][0]["streams"]["retry"] = 1
        self.assertCountEqual(budgets.report(plan, runs)["violations"], [
            dict(run_id="candidate-5", metric=name, observed=value)
            for name, value in (("textures", 5), ("cache_growth_bytes", 1), ("transfer_bytes", 101))
        ])

    def test_last_idle_sample_at_eleven_seconds_and_no_later(self):
        plan, runs = fixture()
        row = runs[0]
        row["idle_ns"] += 10**9
        for update in row["updates"]:
            update["input_ns"] += 2 * 10**9
            update["visible_ns"] += 2 * 10**9
        self.assertEqual(budgets.report(plan, runs)["violations"], [])
        row["idle_ns"] += 1
        with self.assertRaises(ValueError):
            budgets.report(plan, runs)

    def test_cli_reads_only_and_flags_single_overrun(self):
        plan, runs = fixture()
        plan["limits"]["update_ms"] = 11
        with tempfile.TemporaryDirectory() as root:
            first, second = Path(root)/"plan.json", Path(root)/"runs.json"
            first.write_text(json.dumps(plan))
            second.write_text(json.dumps(runs))
            command = [sys.executable, "-B", budgets.__file__, first, second]

            def check(status):
                original = [p.read_bytes() for p in (first, second)]
                output = subprocess.run(command, capture_output=True, cwd=root)
                self.assertEqual(output.returncode, status, output.stderr)
                self.assertEqual(original, [p.read_bytes() for p in (first, second)])
                return output.stdout

            self.assertEqual(check(0), check(0))
            runs[5]["updates"][0]["visible_ns"] += 10_000_000
            second.write_text(json.dumps(runs))
            self.assertEqual(json.loads(check(1))["violations"],
                             [dict(run_id="candidate-1", metric="update_ms", observed=12)])
            second.write_text('{"a": 1, "a": 2}')
            check(2)


if __name__ == "__main__":
    unittest.main()
