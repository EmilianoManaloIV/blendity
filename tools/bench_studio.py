# SPDX-License-Identifier: GPL-2.0-or-later
"""Run the task 0866 CPU probe during a Hub-reserved quiet window."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import statistics
import subprocess
import sys


EXPECTED = {
    "seed": [],
    "project": [("first_open", 1), ("warm_open", 1), ("extrude_frame", 3), ("adjust_frame", 3)],
    "draw": [("draw_move", 1)] * 16 + [("draw_release", 1)],
    "uv": [(name, 10000) for name in ("standard", "quick", "compact")],
    "shade": [("bricks_image", 2073600)] * 3 + [("bricks_live", 2073600)] * 3,
    "import": [("obj_decode", 20000)],
}


def parse(route, log, code):
    rows, markers = [], []
    for line in log.splitlines():
        if line.startswith("0866-pass,"):
            markers.append((line, len(rows)))
        if not line.startswith("0866,"):
            continue
        _, name, work, wall, caller, process, peak = line.split(",")
        times = [float(value) for value in (wall, caller, process)]
        if any(not math.isfinite(t) or t < 0 for t in times) or int(peak) <= 0:
            raise ValueError("invalid resource counters")
        rows.append(dict(name=name, work=int(work), wall_ms=times[0], caller_ms=times[1],
                         process_ms=times[2], process_peak_bytes=int(peak)))
    if (code or markers != [("0866-pass," + route, len(rows))] or
            [(r["name"], r["work"]) for r in rows] != EXPECTED[route]):
        raise ValueError(f"{route} failed or incomplete, see raw log (exit {code})")
    return rows


def make_grid(path):
    with path.open("x", encoding="ascii", newline="\n") as out:
        for y in range(101):
            for x in range(101):
                out.write(f"v {x} {y} 0\n")
        for y in range(100):
            for x in range(100):
                i = 1 + x + 101 * y
                out.write(f"f {i} {i+1} {i+102}\nf {i} {i+102} {i+101}\n")


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("probe", type=Path)
    cli.add_argument("output", type=Path, help="new scratch directory, outside the checkout")
    cli.add_argument("--source", required=True, help="full commit of the linked engine")
    cli.add_argument("--passes", type=int, default=3)
    cli.add_argument("--threads", type=int, default=4)
    args = cli.parse_args()
    exe = args.probe.resolve(strict=True)
    root = args.output.resolve()
    if args.passes < 1 or args.threads < 1 or Path(__file__).resolve().parents[1] in (root, *root.parents):
        cli.error("provide positive counts and an external scratch directory")
    root.mkdir()
    receipt = dict(command=sys.argv, engine_source=args.source, system=platform.platform(),
                   probe=str(exe), sha256=digest(exe), threads=args.threads, runs=[])
    for trial in range(args.passes):
        run = root / str(trial)
        run.mkdir()
        (run / ".studio-0866").touch()
        env = {k: v for k, v in os.environ.items() if not k.startswith("BLENDITY_")}
        env["BLENDITY_THREADS"] = str(args.threads)
        for key in ("PROJECT", "TRASH", "PREFS_DIR", "CACHE_DIR", "AI_DIR"):
            path = run / key.lower()
            path.mkdir()
            env["BLENDITY_" + key] = str(path)
        temp = run / "temp"
        temp.mkdir()
        env.update(TMP=str(temp), TEMP=str(temp), TMPDIR=str(temp))
        for route in EXPECTED:
            result = subprocess.run([str(exe), route], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                    cwd=run, env=env, timeout=180)
            (run / (route + ".log")).write_bytes(result.stdout)
            rows = parse(route, result.stdout.decode("utf-8", "replace"), result.returncode)
            receipt["runs"].append(dict(trial=trial, route=route, rows=rows))
            if route == "seed":
                make_grid(run / "project" / "grid.obj")
    if digest(exe) != receipt["sha256"]:
        raise ValueError("probe changed during collection")
    summary = {}
    for run in receipt["runs"]:
        for row in run["rows"]:
            summary.setdefault(row["name"], []).append(row)
    receipt["summary"] = {
        name: dict(samples=len(rows), median_wall_ms=statistics.median(r["wall_ms"] for r in rows),
                   max_wall_ms=max(r["wall_ms"] for r in rows),
                   median_caller_ms=statistics.median(r["caller_ms"] for r in rows),
                   median_process_ms=statistics.median(r["process_ms"] for r in rows),
                   max_process_peak_bytes=max(r["process_peak_bytes"] for r in rows))
        for name, rows in summary.items()}
    (root / "results.json").write_text(json.dumps(receipt, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
