# SPDX-License-Identifier: GPL-2.0-or-later
"""Collect one reviewed 1.2.2 verification phase per fresh scratch root."""
import argparse
import ctypes
import json
import math
import os
from pathlib import Path
import re
import subprocess
import time

import studio_stress as stress

SECONDS = 7200


def memory(child):
    """Current RSS and process high-water mark in bytes while the child is alive."""
    if os.name == "nt":
        from dev.bench_render_0629 import ProcessMemory
        counters = ProcessMemory()
        counters.size = ctypes.sizeof(counters)
        if ctypes.windll.kernel32.K32GetProcessMemoryInfo(
                ctypes.c_void_p(int(child._handle)), ctypes.byref(counters), counters.size):
            return counters.working_set, counters.peak_working_set
    else:
        try:
            status = Path(f"/proc/{child.pid}/status").read_text()
            fields = dict(re.findall(r"^(VmRSS|VmHWM):\s+(\d+) kB", status, re.M))
            return int(fields["VmRSS"]) * 1024, int(fields["VmHWM"]) * 1024
        except (OSError, KeyError):
            pass
    return None, 0


def launch(folder, argv, soak, timeout, row):
    temp = folder / "temp"
    temp.mkdir()
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith("BLENDITY_")}
    env.update(TMP=str(temp), TEMP=str(temp), TMPDIR=str(temp), OPTIX_CACHE_PATH=str(temp / "optix"))
    for key in ("PREFS_DIR", "CACHE_DIR", "AI_DIR", "PROJECT", "TRASH"):
        path = folder / key.lower()
        path.mkdir()
        env["BLENDITY_" + key] = str(path)
    if "--only" in argv:
        env["BLENDITY_STRESS_EXACT"] = "1"
    cwd = stress.ROOT if "--group" in argv and not soak else folder
    row["cwd"] = str(cwd)
    if soak:
        env.update(BLENDITY_TEST_FILTER="0908:", BLENDITY_SOAK_SECONDS=str(SECONDS))
    with (folder / "run.log").open("xb") as log, (folder / "memory.csv").open("x") as samples:
        samples.write("elapsed_seconds,rss_bytes,peak_bytes\n")
        start = time.monotonic()
        with subprocess.Popen(argv, cwd=cwd, env=env, stdout=log, stderr=subprocess.STDOUT) as child:
            row.update(pid=child.pid, peak_bytes=0, timeout=False)
            while child.poll() is None:
                elapsed = time.monotonic() - start
                current, peak = memory(child)
                if peak:
                    row["peak_bytes"] = max(row["peak_bytes"], peak)
                    samples.write(f"{elapsed:.3f},{current},{peak}\n")
                    samples.flush()
                if elapsed >= timeout:
                    row["timeout"] = True
                    child.kill()  # only the child this invocation launched
                    child.wait()
                    break
                try:
                    child.wait(timeout=min(1, timeout - elapsed))
                except subprocess.TimeoutExpired:
                    pass
            if os.name == "nt":
                row["peak_bytes"] = max(row["peak_bytes"], memory(child)[1])
            row.update(exit=child.returncode, elapsed_seconds=time.monotonic() - start)


def check_native(log, elapsed, soak):
    summary = re.findall(r"^(\d+) checks, (\d+) failed$", log, re.M)
    if (len(summary) != 1 or not int(summary[0][0]) or int(summary[0][1])
            or "[ ok ] " not in log or re.search(r"\[FAIL\]|runtime error:|(?:Address|Leak|Thread|UndefinedBehavior)Sanitizer:", log)):
        raise ValueError("failed or empty test run or sanitizer diagnostics")
    if re.search(r"not run from the source folder|no tests/fixtures/|recording isn.t compared", log, re.I):
        raise ValueError("missing source fixture comparison")
    result = dict(checks=int(summary[0][0]))
    cycles = re.findall(r"^0908 cycle (\d+) completed$", log, re.M)
    editor = re.findall(r"^\[ ok \] 0908: dense edit,.* \((\d+) ms\)$", log, re.M)
    animation = re.findall(r"^\[ ok \] 0908: both Scene views\b.* \((\d+) ms\)$", log, re.M)
    cases = re.findall(r"^\[ ok \] 0908:", log, re.M)
    if len(editor) != 1 or len(animation) != int(not soak) or len(cases) != (1 if soak else 2):
        raise ValueError("missing or unexpected 0908 workflow")
    # Each native timer rounds to the nearest millisecond.
    if not math.isfinite(elapsed) or sum(map(int, editor + animation)) > elapsed * 1000 + len(cases) * 0.5:
        raise ValueError("0908 durations exceed process time")
    if soak:
        if (elapsed < SECONDS or int(editor[0]) < SECONDS * 1000
                or len(cycles) < 2 or any(int(n) != i for i, n in enumerate(cycles, 1))
                or result["checks"] < len(cycles)):
            raise ValueError("short or incomplete 0908 soak")
        result.update(cycles=len(cycles), test_ms=int(editor[0]))
    elif cycles != ["1"]:
        raise ValueError("expected one complete editor cycle")
    return result


def worst_wait(path):
    waits = []
    for title, rows in stress.comparison_tables(path).items():
        for head, body in stress.perf_suite.split_tables(rows):
            for i, column in enumerate(head[1:], 1):
                scale = stress.duration_scale(column)
                if scale:
                    for row in body:
                        value = stress.measurement(row, i, column)
                        if value is not None:
                            if column.endswith("(mean / most)") and " / " in row[i]:
                                value = float(row[i].split(" / ")[1])
                            waits.append((scale * value, title, row[0], column))
    return max(waits, default=None)


def collect(folder, plan, row):
    phase = plan["phase"]
    soak = phase == "soak"
    argv = (stress.command(folder, plan) if phase == "stress"
            else [plan["exe"], "--group", plan["groups"]])
    exe = Path(plan["exe"])
    row.update(argv=argv, status="running")
    if stress.digest(exe) != plan["sha256"]:
        raise ValueError("binary changed")
    if phase in ("native", "sanitizer") and "livelink" in plan["groups"].split(","):
        row["livelink_sha256"] = stress.digest(stress.ROOT / "tests/fixtures/livelink_stream.bin")
    folder.mkdir()
    launch(folder, argv, soak, plan["timeout_seconds"], row)
    log = folder / "run.log"
    row.update(log_sha256=stress.digest(log), memory_sha256=stress.digest(folder / "memory.csv"))
    if row["timeout"]:
        raise ValueError("timeout / possible hang")
    if row["exit"]:
        raise ValueError(f"failure or crash (exit {row['exit']})")
    if stress.digest(exe) != plan["sha256"]:
        raise ValueError("binary changed during run")
    if phase == "stress":
        stress.save(folder / "exit.json", dict(argv=argv, exit=0, sha256=plan["sha256"],
                    project=str(folder / "temp/blendity_stress/project"), source=plan["source"]))
        row.update(stress.inspect(folder, plan))
        if row["executed"] != [folder.name]:
            raise ValueError("expected exactly one stress section per fresh project")
        row["worst_reported_ms"] = worst_wait(folder / "latest.md")
    else:
        text = log.read_text(encoding="utf-8", errors="replace")
        row.update(check_native(text, row["elapsed_seconds"], soak))
        if "livelink_sha256" in row and "[ ok ] livelink: the recorded session (tests/fixtures/livelink_stream.bin" not in text:
            raise ValueError("missing LiveLink recording test")
        row["review_lines"] = [i for i, line in enumerate(text.splitlines(), 1) if stress.ALERT.search(line)
                               and not re.fullmatch(r"\d+ checks, 0 failed", line)]
    row["status"] = "review" if row["review_lines"] or not row["peak_bytes"] else "complete"


def run(args):
    names = stress.registry(stress.SOURCE.read_text(encoding="utf-8"))
    stress.prepare(args, names)
    plan = json.loads((args.root / "plan.json").read_text(encoding="utf-8"))
    plan.update(phase=args.phase, groups=args.groups, timeout_seconds=args.timeout,
                soak_seconds=SECONDS if args.phase == "soak" else None)
    if args.phase == "stress":
        plan["environment"] = {"BLENDITY_STRESS_EXACT": "1"}
    else:
        plan.pop("threads", None)
        (args.root / "plan.json").write_text(json.dumps(plan, indent=2), encoding="utf-8")
    jobs = names if args.phase == "stress" else [args.phase]
    rows = {name: dict(status="pending") for name in jobs}
    report = dict(plan=plan, runs=rows, skipped=args.skip,
                  open_checks=["match binary hash to reviewed build log and source",
                               "review device coverage, outputs, waits and memory",
                               "verify sanitizer instrumentation and affected groups",
                               "reconcile all phases before release"],
                  other_phases=sorted({"stress", "native", "sanitizer", "soak"} - {args.phase}))
    for name, row in rows.items():
        if name in args.skip:
            row.update(status="skipped", reason=args.skip[name])
    stress.save(args.root / "summary.json", report)
    for name, row in rows.items():
        if row["status"] == "pending":
            try:
                collect(args.root / name, plan, row)
            except (OSError, ValueError) as error:
                row.update(status="failed", error=str(error))
        temp = args.root / "progress.tmp"
        stress.save(temp, report)
        temp.replace(args.root / "summary.json")
        if row["status"] == "failed":
            return 1
    return 2 if any(r["status"] != "complete" for r in rows.values()) else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("phase", choices=("stress", "soak", "native", "sanitizer"))
    parser.add_argument("root", type=Path)
    parser.add_argument("exe", type=Path)
    parser.add_argument("--review", required=True, help="review and matching build logs")
    parser.add_argument("--configuration", required=True, help="host, devices, libraries and flags")
    parser.add_argument("--threads", type=int, help="stress only (default 4)")
    parser.add_argument("--groups", help="comma-separated affected groups including editor, animation and modeling")
    parser.add_argument("--timeout", type=int, default=10800, help="seconds per process")
    parser.add_argument("--skip", action="append", default=[], help="registered section=reason")
    args = parser.parse_args()
    args.root = args.root.resolve()
    if args.threads is not None and args.phase != "stress":
        parser.error("--threads only applies to stress")
    if args.threads is None:
        args.threads = 4  # studio_stress.prepare requires this field
    if not args.configuration.strip() or args.timeout <= (SECONDS if args.phase == "soak" else 0):
        parser.error("supply configuration and a timeout longer than the requested duration")
    if args.phase in ("native", "sanitizer"):
        if not args.groups or not {"editor", "animation", "modeling"} <= set(args.groups.split(",")):
            parser.error("include editor, animation and modeling in --groups")
    elif args.groups:
        parser.error("--groups only applies to native and sanitizer")
    elif args.phase == "soak":
        args.groups = "editor"
    skips = {}
    names = stress.registry(stress.SOURCE.read_text(encoding="utf-8"))
    for entry in args.skip:
        name, _, reason = entry.partition("=")
        if args.phase != "stress" or name not in names or name in skips or not reason.strip():
            parser.error("use --skip section=reason once per unavailable stress section")
        skips[name] = reason
    args.skip = skips
    return run(args)


if __name__ == "__main__":
    raise SystemExit(main())
