# SPDX-License-Identifier: GPL-2.0-or-later
"""Summarize one completed soak_122.py receipt without editing it."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import statistics

import soak_122 as soak


def require(condition, message):
    if not condition:
        raise ValueError(message)


def checked_text(path, expected):
    data = path.read_bytes()
    require(hashlib.sha256(data).hexdigest() == expected, f"{path.name} digest mismatch")
    return data.decode("utf-8").replace("\r\n", "\n")


def read_counts(log, cycles):
    entries = []
    cycle = 0
    for line in log.splitlines():
        if line.startswith("0908 cycle"):
            require(line == f"0908 cycle {cycle + 1} completed", "invalid cycle sequence")
            cycle += 1
        elif line.startswith("0908 retained log"):
            match = re.fullmatch(r"0908 retained log entries ([0-9]+)", line)
            require(match and cycle, "invalid retained entry record")
            count = int(match[1])
            require(not entries or count >= entries[-1]["entries"], "retained log count decreased")
            entries.append(dict(cycle=cycle, entries=count))
    if entries:
        require([v["cycle"] for v in entries] == [1, *range(100, cycles + 1, 100)],
                "incomplete retained entry sequence")
    return entries


def residency(text, elapsed, peak, timeout):
    lines = text.splitlines()
    require(lines and lines[0] == "elapsed_seconds,rss_bytes,peak_bytes", "invalid memory header")
    # Anchor the two comparison windows to the actual start and end. Distribute
    # the final cycle's overrun across the middle windows without dropping samples.
    edges = [0, *(600 + i * (elapsed - 1200) / 10 for i in range(10)), elapsed - 600, elapsed]
    buckets = [[] for _ in range(12)]
    index = 0
    last = -1
    high = 0
    gap = 0
    for number, line in enumerate(lines[1:], 2):
        require(re.fullmatch(r"[0-9]+(?:\.[0-9]+)?,[0-9]+,[0-9]+", line), f"bad memory row {number}")
        t, rss, hwm = line.split(",")
        t, rss, hwm = float(t), int(rss), int(hwm)
        # CSV times are rounded to the nearest millisecond by the collector.
        require(last < t <= min(elapsed, timeout) + 0.0005, f"invalid sample time at row {number}")
        require(0 < rss <= hwm <= peak and high <= hwm, f"invalid memory counters at row {number}")
        gap = max(gap, t - max(0, last))
        last, high = t, hwm
        while index < 11 and t >= edges[index + 1]:
            index += 1
        buckets[index].append(rss)
    require(all(buckets), "empty memory window")
    gap = max(gap, elapsed - last)
    windows = [dict(start_seconds=edges[i], end_seconds=edges[i + 1], samples=len(values),
                    median_bytes=statistics.median(values)) for i, values in enumerate(buckets)]
    return windows, gap, high


def analyze(root):
    try:
        plan = json.loads((root / "plan.json").read_text(encoding="utf-8"))
        report = json.loads((root / "summary.json").read_text(encoding="utf-8"))
        require(isinstance(plan, dict) and plan == report["plan"], "plan mismatch")
        require(plan["phase"] == "soak" and plan["groups"] == "editor"
                and plan["soak_seconds"] == soak.SECONDS, "expected two-hour editor soak")
        require(re.fullmatch("[0-9a-f]{40}", plan["source"]) and re.fullmatch("[0-9a-f]{64}", plan["sha256"])
                and all(isinstance(plan[k], str) and plan[k].strip()
                        for k in ("configuration", "exe", "review", "system")), "missing build identity")
        require(type(plan["timeout_seconds"]) is int and plan["timeout_seconds"] > soak.SECONDS,
                "invalid soak timeout")
        require(set(report["runs"]) == {"soak"} and report["skipped"] == {}, "unexpected or skipped runs")
        row = report["runs"]["soak"]
        require(row["status"] == "complete" and row["timeout"] is False and type(row["exit"]) is int
                and row["exit"] == 0 and row["review_lines"] == [], "incomplete or flagged soak")
        require(row["argv"] == [plan["exe"], "--group", "editor"], "unexpected invocation")
        elapsed, peak = row["elapsed_seconds"], row["peak_bytes"]
        require(type(elapsed) in (int, float) and math.isfinite(elapsed) and elapsed >= soak.SECONDS
                and type(peak) is int and 0 < peak < 2**64, "invalid duration or peak")
        log = checked_text(root / "soak/run.log", row["log_sha256"])
        memory = checked_text(root / "soak/memory.csv", row["memory_sha256"])
        native = soak.check_native(log, elapsed, True)
        require(all(type(row[k]) is int and row[k] == v for k, v in native.items()), "native counts mismatch")
        require(not any(soak.stress.ALERT.search(line) and not re.fullmatch(r"\d+ checks, 0 failed", line)
                        for line in log.splitlines()), "review native diagnostics")
        counts = read_counts(log, native["cycles"])
        windows, gap, sampled_peak = residency(memory, elapsed, peak, plan["timeout_seconds"])
        # Windows can collect a final high-water mark from the child handle after exit.
        if plan["system"].startswith("Linux"):
            require(peak == sampled_peak, "Linux peak differs from recorded samples")
    except (OSError, KeyError, TypeError, OverflowError) as exc:
        raise ValueError(f"invalid soak receipt: {exc}") from exc
    warnings = []
    if not counts:
        warnings.append("No retained log counts recorded.")
    if gap > 5:
        warnings.append("Memory samples more than five seconds apart or missing near a boundary.")
    first, last = windows[0]["median_bytes"], windows[-1]["median_bytes"]
    return dict(source=plan["source"], sha256=plan["sha256"], configuration=plan["configuration"],
                system=plan["system"], sampled_peak_bytes=sampled_peak,
                elapsed_seconds=elapsed, **native, peak_bytes=peak, windows=windows,
                first_bytes=first, last_bytes=last, delta_bytes=last - first,
                max_gap_seconds=gap, log_entries=counts, warnings=warnings,
                scope="Process residency only. Does not attribute allocations or establish release readiness.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path, help="completed soak receipt directory")
    args = parser.parse_args()
    try:
        report = analyze(args.root)
    except ValueError as exc:
        parser.exit(1, f"{exc}\n")
    print(json.dumps(report, indent=2, allow_nan=False))
    return 2 if report["warnings"] else 0


if __name__ == "__main__":
    raise SystemExit(main())
