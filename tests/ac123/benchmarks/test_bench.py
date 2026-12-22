# SPDX-License-Identifier: GPL-2.0-or-later
"""Independent 0934 protocol checks with synthetic manifests and samples only."""
import copy
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools" / "ac123"))
import bench


MODEL_COUNTS = {"connected": 3, "taper": 6, "door": 3, "batch": 300}
PREVIEWS = [(name, phase) for name in MODEL_COUNTS for phase in ("cold", "warm")]
SCRIPT = "0934-synthetic.sh"
CLEAN_WINDOW = f"""12:00:00 WINDOW START
12:00:01 start {SCRIPT}
12:04:00 end {SCRIPT} exit=0
12:04:00 WINDOW END
12:04:00 locks dropped; taint lines: 0
"""
MS = 1_000_000
REFUSAL = "The connected door needs at least three parts."
TAPER_DIAGNOSTIC = "Couverture échantillonnée."


def digest(value):
    canonical = json.dumps(value, sort_keys=True, allow_nan=False).encode()
    return hashlib.sha256(canonical).hexdigest()


def frozen_manifest(backend="jolt"):
    plan = dict(seed=934, warmups=5, measured=30, steps=90, hz=60, padding=0,
                edit_height=1.9, refit_padding=0.05, capsule=[0.2, 1.8], speed=4,
                timer="MSVC steady_clock ns", memory="PeakWorkingSetSize bytes")
    build = dict(
        driver=str(Path.cwd() / "synthetic-driver.exe"),
        release=str(Path.cwd() / "synthetic-release.exe"),
        build_log=str(Path.cwd() / "synthetic-build.txt"), revision="f" * 40,
        backend=backend, compiler="synthetic-msvc", linker="synthetic-link",
        sdk="synthetic-sdk", flags="/O2", jolt="synthetic-jolt" if backend == "jolt" else "none",
        workers="4", window_script=SCRIPT, configuration="Windows-x64-Release",
    )
    models = {
        name: f"{int(backend == 'jolt')} {name} shared identity pad0 "
              f"limit{32 if name == 'taper' else 3} vertices 0,0,0 workers 4 qpc 10000000"
        for name in MODEL_COUNTS
    }
    manifest = dict(
        protocol="ac123-934-v1", plan=plan, machine={
            "host": "synthetic-host", "ram": 16_000_000_000, "threads": 8,
            "cpu": "synthetic CPU", "os": "10.0.22631", "gpu": [{"Name": "synthetic GPU",
            "DriverVersion": "1"}], "power": "synthetic power plan", "priority": "Normal",
        }, build=build, hashes={key: "a" * 64 for key in (
            "driver", "release", "build_log", "runner", "source"
        )}, models=models, model_sha256=digest([models, plan]),
        utc="2026-12-22T00:00:00+00:00", python=sys.version,
    )
    manifest["hashes"]["runtime"] = {"synthetic.dll": "b" * 64}
    manifest["manifest_sha256"] = digest(manifest)
    return manifest


def part_record(part_count, edit_first=False):
    return "".join(
        f"{index + 1},0,{int(edit_first and index == 0)} 0,0,0 "
        f"1,{1.9 if edit_first and index == 0 else 2},1 0,0,0,1,0,0|"
        for index in range(part_count)
    ) + "/"


def capture(manifest):
    token = manifest["manifest_sha256"]
    rows = [dict(status="controls passed", refusal=[REFUSAL], manifest=token)]
    order = [*PREVIEWS, ("door", "edit"), ("batch", "edit")]
    if manifest["build"]["backend"] == "jolt":
        order.append(("door", "physics"))
    for name, phase in order:
        count = MODEL_COUNTS[name]
        if name == "batch":
            output = "".join(part_record(3, phase == "edit" and owner == 49) for owner in range(100))
        else:
            output = part_record(count, phase == "edit")
        for index in range(35):
            ms = 100 + index if index < 5 else index - 4
            # One outlier per 90-step replay raises the replay mean by exactly 1 ms.
            steps = [ms * MS] * 89 + [(ms + 90) * MS] if phase == "physics" else []
            rows.append(dict(case=f"{name}/{phase}", index=index, before_bytes=1024,
                             peak_bytes=2048 + index, parts=count, output=output,
                             sampled=name == "taper", diagnostic=TAPER_DIAGNOSTIC if name == "taper" else "",
                             ns=0 if steps else ms * MS, steps_ns=steps, manifest=token))
    return [*rows, dict(status="complete", manifest=token)]


def sample(rows, case, index):
    return next(row for row in rows if row.get("case") == case and row.get("index") == index)


class ManifestTests(unittest.TestCase):
    def test_manifest_accepts_exact_frozen_inputs(self):
        bench.validate(frozen_manifest())

    def test_changed_host_flags_seed_mesh_hash_and_missing_backend_are_rejected(self):
        mutations = (
            ("host", lambda m: m["machine"].update(host="different-host")),
            ("flags", lambda m: m["build"].update(flags="/Od")),
            ("seed", lambda m: m["plan"].update(seed=935)),
            ("model hash", lambda m: m.update(model_sha256="0" * 64)),
            ("model geometry", lambda m: m["models"].update(door=m["models"]["door"].replace("0,0,0", "0,1,0"))),
            ("backend", lambda m: m["build"].pop("backend")),
        )
        for label, change in mutations:
            with self.subTest(pin=label):
                manifest = frozen_manifest()
                change(manifest)
                with self.assertRaises(ValueError):
                    bench.validate(manifest)

    def test_host_rejects_missing_driver_version_on_any_gpu(self):
        machine = frozen_manifest()["machine"]
        machine["gpu"].append({"Name": "synthetic second GPU"})
        with patch.object(bench.subprocess, "check_output", return_value=json.dumps(machine)):
            with self.assertRaisesRegex(ValueError, "GPU.*driver"):
                bench.machine()

    def test_live_host_and_artifact_drift_prevent_driver_launch(self):
        manifest = frozen_manifest()
        for changed in ("machine", "hashes"):
            with self.subTest(pin=changed), tempfile.TemporaryDirectory(prefix="ac123-0934-test-") as tmp:
                raw = Path(tmp) / "raw.jsonl"
                machine = dict(manifest["machine"])
                hashes = dict(manifest["hashes"])
                if changed == "machine":
                    machine["host"] = "different-host"
                else:
                    hashes["build_log"] = "0" * 64
                with patch.object(bench, "machine", return_value=machine), \
                        patch.object(bench, "artifacts", return_value=hashes), \
                        patch.object(bench, "invoke") as invoke:
                    with self.assertRaisesRegex(ValueError, "drift"):
                        bench.run(manifest, raw)
                    invoke.assert_not_called()
                evidence = [json.loads(line) for line in raw.read_text(encoding="utf8").splitlines()]
                self.assertEqual(len(evidence), 1)
                self.assertEqual(evidence[0]["manifest"], manifest["manifest_sha256"])
                self.assertIn("error", evidence[0])


class SeriesTests(unittest.TestCase):
    def setUp(self):
        self.manifest = frozen_manifest()
        self.rows = capture(self.manifest)

    def test_preview_and_edit_exclude_warmups_and_use_nearest_rank(self):
        summary = bench.summarize(self.manifest, self.rows, CLEAN_WINDOW)
        for case, result in summary["series"].items():
            if case == "door/physics":
                continue
            with self.subTest(case=case):
                self.assertEqual(result["n"], 30)
                self.assertEqual(result["median_ms"], 15.5)
                self.assertEqual(result["p95_ms"], 29)
                self.assertEqual(result["parts"], MODEL_COUNTS[case.split("/")[0]])
                self.assertEqual(result["resolution_ms"], 0.0001)
        cold = summary["series"]["door/cold"]
        self.assertEqual(cold["min_peak_bytes"], 2053)
        self.assertEqual(cold["peak_bytes"], 2082)

    def test_physics_p95_uses_replay_means_and_retains_separate_step_summaries(self):
        first = sample(self.rows, "door/physics", 5)
        last = sample(self.rows, "door/physics", 34)
        first["steps_ns"], last["steps_ns"] = last["steps_ns"], first["steps_ns"]
        result = bench.summarize(self.manifest, self.rows, CLEAN_WINDOW)["series"]["door/physics"]
        self.assertEqual(result["n"], 30)
        self.assertEqual(result["median_ms"], 16.5)
        self.assertEqual(result["p95_ms"], 30)
        self.assertEqual(result["replay_mean_ms"], [31, *range(3, 31), 2])
        self.assertEqual(result["replay_p95_ms"], [30, *range(2, 30), 1])
        self.assertEqual(result["pooled_p95_ms"], 29)

    def test_reduced_physics_is_unavailable_without_zero_cost_samples(self):
        manifest = frozen_manifest("reduced")
        summary = bench.summarize(manifest, capture(manifest), CLEAN_WINDOW)
        self.assertEqual(summary["physics"], "unavailable")
        self.assertNotIn("door/physics", summary["series"])

    def test_capture_rejects_missing_duplicate_and_extra_samples(self):
        row = sample(self.rows, "door/cold", 10)
        index = self.rows.index(row)
        for label, replacement in (("missing", []), ("duplicate", [row, row]),
                                   ("extra", [*self.rows[1:-1], row])):
            with self.subTest(samples=label):
                if label == "extra":
                    evidence = [self.rows[0], *replacement, self.rows[-1]]
                else:
                    evidence = [*self.rows[:index], *replacement, *self.rows[index + 1:]]
                with self.assertRaises(ValueError):
                    bench.summarize(self.manifest, evidence, CLEAN_WINDOW)

    def test_capture_rejects_taint_unsuccessful_exit_and_missing_end(self):
        windows = (
            CLEAN_WINDOW.replace("12:04:00 WINDOW END", "12:03:10 TAINT: 1 build/test processes\n12:04:00 WINDOW END"),
            CLEAN_WINDOW.replace("exit=0", "exit=1"),
            CLEAN_WINDOW.replace("12:04:00 WINDOW END\n", ""),
            CLEAN_WINDOW.replace("taint lines: 0", "taint lines: 1"),
        )
        for log in windows:
            with self.subTest(log=log), self.assertRaises(ValueError):
                bench.summarize(self.manifest, self.rows, log)

    def test_capture_rejects_mismatched_manifest_or_failed_rows(self):
        row = sample(self.rows, "door/cold", 5)
        for fields in ({"manifest": "0" * 64}, {"error": "timeout"}):
            with self.subTest(fields=fields):
                evidence = [dict(r, **fields) if r is row else r for r in self.rows]
                with self.assertRaises(ValueError):
                    bench.summarize(self.manifest, evidence, CLEAN_WINDOW)

    def test_cold_and_warm_must_produce_same_geometry(self):
        for row in self.rows:
            if row.get("case") == "door/warm":
                row["output"] = row["output"].replace("0,0,0 1,2,1", "1,0,0 1,2,1")
        with self.assertRaisesRegex(ValueError, "mismatch"):
            bench.summarize(self.manifest, self.rows, CLEAN_WINDOW)

    def test_cold_and_warm_must_produce_same_success_diagnostic(self):
        for row in self.rows:
            if row.get("case") == "taper/warm":
                row["diagnostic"] = "Different diagnostic for the same geometry."
        with self.assertRaisesRegex(ValueError, "cold mismatch"):
            bench.summarize(self.manifest, self.rows, CLEAN_WINDOW)

    def test_capture_rejects_wrong_observed_sampled_state(self):
        for case, wrong_value in (("taper/cold", False), ("door/warm", True), ("taper/warm", 1)):
            with self.subTest(case=case, sampled=wrong_value):
                evidence = copy.deepcopy(self.rows)
                sample(evidence, case, 7)["sampled"] = wrong_value
                with self.assertRaisesRegex(ValueError, "coverage"):
                    bench.summarize(self.manifest, evidence, CLEAN_WINDOW)

    def test_capture_requires_one_nonempty_connected_refusal_diagnostic(self):
        for reason in (None, [], [""], [" "], [REFUSAL, "Another reason"]):
            with self.subTest(refusal=reason), self.assertRaisesRegex(ValueError, "refusal"):
                control = self.rows[0].copy()
                if reason is None:
                    control.pop("refusal")
                else:
                    control["refusal"] = reason
                bench.summarize(self.manifest, [control, *self.rows[1:]], CLEAN_WINDOW)

    def test_capture_rejects_wrong_parts_negative_duration_and_bad_memory(self):
        for label, fields in (("parts", {"parts": 299}), ("duration", {"ns": -1}),
                              ("memory", {"peak_bytes": 1023})):
            with self.subTest(field=label):
                evidence = copy.deepcopy(self.rows)
                sample(evidence, "batch/cold", 5).update(fields)
                with self.assertRaises(ValueError):
                    bench.summarize(self.manifest, evidence, CLEAN_WINDOW)

    def test_incomplete_physics_replay_cannot_supply_a_comparison(self):
        sample(self.rows, "door/physics", 5)["steps_ns"].pop()
        with self.assertRaises(ValueError):
            bench.summarize(self.manifest, self.rows, CLEAN_WINDOW)


class DriverEvidenceTests(unittest.TestCase):
    def test_driver_iteration_index_cannot_be_silently_reassigned(self):
        with self.assertRaises(ValueError):
            bench.parse(f"ROW 7 1024 2048 3 {MS} #0:#{part_record(3)}", 0, "cold")
        with self.assertRaises(ValueError):
            bench.parse(f"ROW 1 1024 2048 3 {MS} #0:#{part_record(3)}", 2, "warm")

    def test_capture_can_summarize_synthetic_driver_responses(self):
        manifest = frozen_manifest("reduced")
        series = {}
        for row in capture(manifest)[1:-1]:
            series.setdefault(row["case"], []).append(row)
        cold_launches = {name: 0 for name in MODEL_COUNTS}

        def reply(args, **kwargs):
            _, name, phase = args
            self.assertEqual(kwargs["input"].strip(), manifest["models"][name])
            if phase == "check":
                stdout = f"REFUSAL {REFUSAL}\n" if name == "connected" else ""
                stdout += "CHECK OK\n"
            else:
                group = series[f"{name}/{phase}"]
                if phase == "cold":
                    launch = cold_launches[name]
                    cold_launches[name] += 1
                    group = group[launch:launch + 1]
                stdout = "".join(
                    f'ROW {i} {row["before_bytes"]} {row["peak_bytes"]} {row["parts"]} '
                    f'{row["ns"]} #{int(row["sampled"])}:{row["diagnostic"].encode("utf8").hex()}#{row["output"]}\n'
                    for i, row in enumerate(group)
                )
            return subprocess.CompletedProcess(args, 0, stdout=stdout, stderr="")

        with tempfile.TemporaryDirectory(prefix="ac123-0934-test-") as tmp:
            raw = Path(tmp) / "raw.jsonl"
            with patch.object(bench, "machine", return_value=manifest["machine"]), \
                    patch.object(bench, "artifacts", return_value=manifest["hashes"]), \
                    patch.object(bench.subprocess, "run", side_effect=reply):
                bench.run(manifest, raw)
            rows = [json.loads(line) for line in raw.read_text(encoding="utf8").splitlines()]
        self.assertEqual(cold_launches, dict.fromkeys(MODEL_COUNTS, 35))
        self.assertEqual(len(rows), 352)
        self.assertEqual(rows[0]["refusal"], [REFUSAL])
        taper = sample(rows, "taper/warm", 5)
        self.assertIs(taper["sampled"], True)
        self.assertEqual(taper["diagnostic"], TAPER_DIAGNOSTIC)
        result = bench.summarize(manifest, rows, CLEAN_WINDOW)
        self.assertEqual(result["series"]["batch/warm"]["p95_ms"], 29)

    def test_partial_driver_rows_are_retained_alongside_failure(self):
        for failure in ("incomplete", "nonzero", "timeout"):
            with self.subTest(failure=failure):
                self.assert_retains_partial_rows(failure)

    def assert_retains_partial_rows(self, failure):
        manifest = frozen_manifest()
        driver_row = f"ROW 0 1024 2048 3 {MS} #0:#{part_record(3)}\n"

        def reply(args, **kwargs):
            phase = args[2]
            if phase == "check":
                stdout = f"REFUSAL {REFUSAL}\n" if args[1] == "connected" else ""
                return subprocess.CompletedProcess(args, 0, stdout=stdout + "CHECK OK\n", stderr="")
            if phase == "warm" and failure == "timeout":
                raise subprocess.TimeoutExpired(args, 180, output=driver_row.encode())
            code = int(phase == "warm" and failure == "nonzero")
            error = "synthetic driver failure" if code else ""
            return subprocess.CompletedProcess(args, code, stdout=driver_row, stderr=error)

        with tempfile.TemporaryDirectory(prefix="ac123-0934-test-") as tmp:
            raw = Path(tmp) / "raw.jsonl"
            with patch.object(bench, "machine", return_value=manifest["machine"]), \
                    patch.object(bench, "artifacts", return_value=manifest["hashes"]), \
                    patch.object(bench.subprocess, "run", side_effect=reply):
                with self.assertRaises((ValueError, subprocess.TimeoutExpired)):
                    bench.run(manifest, raw)
            evidence = [json.loads(line) for line in raw.read_text(encoding="utf8").splitlines()]
        self.assertEqual(evidence[-1]["case"], "connected/warm")
        self.assertIn("error", evidence[-1])
        received = [r for r in evidence if r.get("case") == "connected/warm" and "ns" in r]
        self.assertEqual([(r["index"], r["ns"]) for r in received], [(0, MS)])


if __name__ == "__main__":
    unittest.main()
