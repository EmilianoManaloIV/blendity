# SPDX-License-Identifier: GPL-2.0-or-later
"""Run the task 0866 CPU probe during a Hub-reserved quiet window."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import re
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
    proof = [line for line in log.splitlines() if line.startswith(("0866-edit,", "0866-pixels,"))]
    if route == "project":
        if len(proof) != 1 or not re.fullmatch(r"0866-edit,[0-9]+,[0-9]+,1", proof[0]):
            raise ValueError("missing adjustment or single-Undo evidence")
        _, moved, total, _ = proof[0].split(",")
        if not 0 < int(moved) <= int(total):
            raise ValueError("invalid adjustment")
        rows[-1].update(moved_vertices=int(moved), vertices=int(total), undo_steps=1)
    elif route == "shade":
        if len(proof) != 1 or not re.fullmatch(r"0866-pixels,[0-9a-f]{64},[0-9a-f]{64},[0-9]+", proof[0]):
            raise ValueError("missing or malformed close-up evidence")
        _, image, live, changed = proof[0].split(",")
        if image == live or not 0 < int(changed) <= 1920 * 1080:
            raise ValueError("invalid live versus image evidence")
        for row in rows:
            row["pixel_sha256"] = image if row["name"] == "bricks_image" else live
            row["different_pixels"] = int(changed)
    elif proof:
        raise ValueError("unexpected correctness evidence")
    return rows


def compare_pixels(rows, expected):
    actual = dict(bricks_image=rows[0]["pixel_sha256"], bricks_live=rows[-1]["pixel_sha256"],
                  different_pixels=rows[0]["different_pixels"])
    if expected is not None and expected != actual:
        raise ValueError("close-up differs from reference")
    return actual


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


def input_hashes(project):
    hashes = {}
    for name in ("Blendity.project", "Assets/Scenes/Entry.scene", "grid.obj"):
        path = project / name
        if path.resolve() != path or not path.is_file() or not path.stat().st_size:
            raise ValueError(f"missing or redirected input: {name}")
        hashes[name] = digest(path)
    return hashes


def measurements(route, rows):
    # 0866 times a single synchronous step or flush. No display/presentation
    # timestamp is available. Only first_open precedes the open warmup.
    renderer = {"project": "CPU viewport", "draw": "CPU viewport",
                "shade": "CPU Renderer3D"}.get(route)
    events = []
    for index, row in enumerate(rows):
        name = row["name"]
        if name == "first_open":
            phase = "cold"
        elif name == "warm_open" or route == "shade":
            phase = "repeat"
        else:
            phase = "stroke" if route == "draw" else "single"
        end = row["wall_ms"]
        events.append(dict(operation=name, sample=index, phase=phase, input_ms=0,
                           first_feedback_ms=end if renderer else None,
                           first_usable_frame_ms=end if renderer else None,
                           completion_ms=end, process_peak_bytes=row["process_peak_bytes"],
                           renderer=renderer, frame_boundary="headless return" if renderer else None))
    return events


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("probe", type=Path)
    cli.add_argument("output", type=Path, help="new scratch directory, outside the checkout")
    cli.add_argument("--source", required=True, help="full commit of the linked engine")
    cli.add_argument("--reference", type=Path, help="approved baseline results.json for exact display checks")
    cli.add_argument("--passes", type=int, default=3)
    cli.add_argument("--threads", type=int, default=4)
    args = cli.parse_args()
    exe = args.probe.resolve(strict=True)
    root = args.output.resolve()
    if args.passes < 1 or args.threads < 1 or Path(__file__).resolve().parents[1] in (root, *root.parents):
        cli.error("provide positive counts and an external scratch directory")
    reference = None
    if args.reference:
        reference = json.loads(args.reference.read_text(encoding="utf-8"))["pixels"]
        if not isinstance(reference, dict):
            cli.error("reference lacks pixel hashes")
    root.mkdir()
    receipt = dict(command=sys.argv, engine_source=args.source, system=platform.platform(),
                   probe=str(exe), sha256=digest(exe), threads=args.threads, runs=[],
                   runner_sha256=digest(Path(__file__)), evidence=[],
                   hardware=dict(machine=platform.machine(), processor=platform.processor(),
                                 logical_cpus=os.cpu_count(), host=platform.node()))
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
        evidence = dict(trial=trial, routes={})
        receipt["evidence"].append(evidence)
        for route in EXPECTED:
            result = subprocess.run([str(exe), route], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                    cwd=run, env=env, timeout=180)
            (run / (route + ".log")).write_bytes(result.stdout)
            rows = parse(route, result.stdout.decode("utf-8", "replace"), result.returncode)
            evidence["routes"][route] = dict(exit_code=result.returncode,
                                             log_sha256=digest(run / (route + ".log")),
                                             events=measurements(route, rows))
            if route == "shade":
                reference = compare_pixels(rows, reference)
                receipt["pixels"] = reference
            receipt["runs"].append(dict(trial=trial, route=route, rows=rows))
            if route == "seed":
                make_grid(run / "project" / "grid.obj")
                evidence["inputs"] = input_hashes(run / "project")
        if (evidence["inputs"] != input_hashes(run / "project")
                or evidence["inputs"] != receipt["evidence"][0]["inputs"]):
            raise ValueError("studio inputs changed")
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
