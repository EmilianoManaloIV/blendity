# SPDX-License-Identifier: GPL-2.0-or-later
"""Collect in a reserved window or audit a completed 0866 comparison offline."""
import argparse
import json
import math
from pathlib import Path
import re
from statistics import median
import subprocess
import sys

import bench_studio as bench

PAIRS = ("AA", "AB", "BA", "AB", "BA", "AA")
RUNNER = Path(bench.__file__).resolve()


def slots():
    for i, pair in enumerate(PAIRS):
        for j, role in enumerate(pair):
            yield f"{i}-{pair}-{j}", role


def command(folder, role, plan):
    spec = plan[role]
    return [str(RUNNER), spec["probe"], str(folder), "--passes", "1",
            "--source", spec["source"], "--threads", str(plan["threads"])]


def read_pass(folder, role, plan):
    receipt = json.loads((folder / "results.json").read_text(encoding="utf-8"))
    if receipt.get("command") != command(folder, role, plan):
        raise ValueError(f"{folder}: command differs from planned slot")
    project, marker = folder / "0/project", folder / "0/.studio-0866"
    if not project.is_dir() or project.resolve() != project or not marker.is_file() or marker.is_symlink():
        raise ValueError(f"{folder}: missing or redirected scratch project or marker")
    if (receipt["engine_source"] != plan[role]["source"] or receipt["sha256"] != plan[role]["sha256"]
            or receipt["probe"] != plan[role]["probe"] or receipt["threads"] != plan["threads"] or receipt["runner_sha256"] != plan["runner_sha256"]
            or not receipt["system"] or len(receipt["runs"]) != len(bench.EXPECTED)):
        raise ValueError(f"{folder}: inconsistent build, runner or run count")
    groups, proof = {}, {}
    strict = plan.get("evidence_version") == 1
    if strict:
        hardware = receipt.get("hardware")
        if (not isinstance(hardware, dict) or not hardware.get("host") or not hardware.get("machine")
                or not hardware.get("logical_cpus") or "processor" not in hardware):
            raise ValueError("missing hardware identity")
        proof.update(hardware=hardware, inputs=bench.input_hashes(project))
        expected = dict(trial=0, inputs=proof["inputs"], routes={})
    elif "evidence" in receipt or "hardware" in receipt:
        raise ValueError("missing evidence version")
    for route, record in zip(bench.EXPECTED, receipt["runs"]):
        path = folder / "0" / (route + ".log")
        log = path.read_text(encoding="utf-8", errors="replace")
        rows = bench.parse(route, log, 0)
        if strict:
            expected["routes"][route] = dict(exit_code=0, log_sha256=bench.digest(path),
                                             events=bench.measurements(route, rows))
        if record != dict(trial=0, route=route, rows=rows):
            raise ValueError(f"{folder}: log mismatch for {route}")
        if route == "shade":
            proof["pixels"] = bench.compare_pixels(rows, receipt["pixels"])
        elif route == "project":
            proof["edit"] = [rows[-1][k] for k in ("moved_vertices", "vertices", "undo_steps")]
        elif route == "uv":
            lines = [s.split() for s in log.splitlines() if s.startswith("coverage ")]
            if (len(lines) != len(rows) or any(len(line) != 3 or line[1] != row["name"]
                    or not 0 < float(line[2]) <= 1 for line, row in zip(lines, rows))):
                raise ValueError("invalid UV coverage")
            proof["coverage"] = lines
        for row in rows:
            groups.setdefault(row["name"], []).append(row)
    if strict and receipt.get("evidence") != [expected]:
        raise ValueError(f"{folder}: input, log or measurement evidence mismatch")
    return receipt["system"], groups, proof


def stats(rows):
    wall = sorted(r["wall_ms"] for r in rows)
    return dict(samples=len(rows), median_ms=median(wall), p95_ms=wall[math.ceil(.95 * len(wall)) - 1],
                max_ms=wall[-1], caller_cpu_median_ms=median(r["caller_ms"] for r in rows),
                process_cpu_median_ms=median(r["process_ms"] for r in rows),
                process_peak_bytes=max(r["process_peak_bytes"] for r in rows))


def audit(root):
    plan = json.loads((root / "plan.json").read_text(encoding="utf-8"))
    if "evidence_version" in plan and plan["evidence_version"] != 1:
        raise ValueError("unknown evidence version")
    if (plan["pairs"] != list(PAIRS) or plan["threads"] < 1 or not plan["settings"].strip()
            or plan["runner_sha256"] != bench.digest(RUNNER)):
        raise ValueError("invalid schedule, settings or runner")
    for role in "AB":
        if not re.fullmatch("[0-9a-f]{40}", plan[role]["source"]) or not re.fullmatch("[0-9a-f]{64}", plan[role]["sha256"]):
            raise ValueError("missing source or executable identity")
    runs = [read_pass(root / slot, role, plan) for slot, role in slots()]
    system, groups, proof = runs[0]
    if any(host != system or evidence != proof for host, _, evidence in runs):
        raise ValueError("platform or output changed")
    ranking = []
    for name in groups:
        samples = {"A": [], "B": []}
        controls, deltas = [], []
        for i, pair in enumerate(PAIRS):
            left, right = (runs[2*i+j][1][name] for j in range(2))
            delta = stats(right)["median_ms"] - stats(left)["median_ms"]
            if pair == "AA":
                controls.append(delta)
                continue
            samples[pair[0]].extend(left)
            samples[pair[1]].extend(right)
            deltas.append(delta if pair == "AB" else -delta)
        a, b = stats(samples["A"]), stats(samples["B"])
        noise = max(map(abs, controls))
        ranking.append(dict(operation=name, baseline=a, candidate=b, pair_delta_ms=deltas,
                            control_delta_ms=controls, max_control_ms=noise,
                            all_pairs_slower_outside_controls=min(deltas) > noise,
                            median_growth_over_20pct=b["median_ms"] > 1.2 * a["median_ms"]))
    skipped = ["display presentation", "retained memory", "GPU"]
    if "evidence_version" not in plan:
        skipped.append("legacy capture lacks input, hardware and frame receipts")
    return dict(plan=plan, system=system, proof=proof, skipped=skipped,
                ranking=sorted(ranking, key=lambda r: -r["candidate"]["median_ms"]))


def collect(root, args):
    if root.is_relative_to(RUNNER.parents[1]) or args.threads < 1 or not args.settings.strip():
        raise ValueError("use fresh external scratch, positive threads and a build description")
    plan = dict(evidence_version=1, pairs=PAIRS, threads=args.threads, settings=args.settings, runner_sha256=bench.digest(RUNNER))
    for role, (path, source) in zip("AB", (args.baseline, args.candidate)):
        if not re.fullmatch("[0-9a-f]{40}", source):
            raise ValueError("supply full source commits")
        exe = Path(path).resolve(strict=True)
        plan[role] = dict(probe=str(exe), source=source, sha256=bench.digest(exe))
    root.mkdir()
    (root / "plan.json").write_text(json.dumps(plan, indent=2), encoding="utf-8")
    reference = None
    for slot, role in slots():
        folder = root / slot
        subprocess.run([sys.executable, "-B", *command(folder, role, plan)], check=True)
        system, _, proof = read_pass(folder, role, plan)
        if reference is None:
            reference = system, proof
        if reference != (system, proof):
            raise ValueError(f"{slot}: output parity failed")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("root", type=Path)
    sub = cli.add_subparsers(dest="action", required=True)
    sub.add_parser("audit")
    run = sub.add_parser("collect")
    for key in ("baseline", "candidate"):
        run.add_argument("--" + key, nargs=2, metavar=("PROBE", "COMMIT"), required=True)
    run.add_argument("--threads", type=int, default=4)
    run.add_argument("--settings", required=True, help="common build flags, machine and reserved window")
    args = cli.parse_args()
    root = args.root.resolve()
    if args.action == "collect":
        collect(root, args)
    print(json.dumps(audit(root), indent=2))
