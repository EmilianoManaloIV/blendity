# SPDX-License-Identifier: GPL-2.0-or-later
"""Prepare the native door session or summarize its captured stdout."""
import argparse
import json
from pathlib import Path
from statistics import median


def prepare(meshes, output):
    with output.open("x", encoding="ascii") as stream:
        for width in (640, 660):
            door = meshes[f"door-{width}"]
            if door.get("scale", [1, 1]) != [1, 1]:
                raise ValueError("expected millimetres")
            points, triangles = door["vertices"], door["triangles"]
            print(len(points), len(triangles), file=stream)
            for row in points + triangles:
                print(*row, file=stream)


def distribution(samples):
    values = sorted(samples)
    n = len(values)
    return dict(n=n, median_ms=median(values), p95_ms=values[(95*n-1)//100],
                max_ms=values[-1], over_16_7_ms=sum(v > 16.7 for v in values))


def summarize(lines):
    rows = [line.split()[1:] for line in lines if line.startswith("AC0968 ")]
    frames, memory = {}, []
    if not rows or rows.pop() != ["complete"]:
        raise ValueError("missing, skipped or failed session")
    rows.reverse()

    def take(edit, phase, resident=False):
        if not rows or rows[-1][:2] != [str(edit), phase]:
            raise ValueError(f"expected {edit} {phase}")
        _, _, duration, rss = rows.pop()
        ns, size = int(duration), int(rss)
        if resident:
            if size <= 0 or ns:
                raise ValueError("missing memory")
            memory.append(dict(edit=edit, phase=phase, resident_bytes=size))
        else:
            if ns <= 0 or size:
                raise ValueError("invalid frame")
            frames.setdefault(phase, []).append(ns / 1e6)

    take(0, "before", True)
    for edit in range(1, 1001):
        if edit % 100 == 1:
            take(edit, "cancel")
            for _ in range(10):
                take(edit, "settle")
            take(edit, "after_cancel", True)
        take(edit, "request")
        while rows and rows[-1][:2] == [str(edit), "wait"]:
            take(edit, "wait")
        if edit % 100 == 0:
            take(edit, "checkpoint", True)
    take(1000, "end", True)
    if rows:
        raise ValueError("unexpected session data")
    return dict(headless={k: distribution(v) for k, v in frames.items()}, memory=memory,
                growth_bytes=memory[-1]["resident_bytes"] - memory[0]["resident_bytes"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path, help="session log or checked 0933 meshes.json")
    parser.add_argument("--prepare", type=Path, help="write new native door input")
    args = parser.parse_args()
    with args.input.open(encoding="utf-8-sig") as source:
        if args.prepare:
            prepare(json.load(source), args.prepare)
        else:
            print(json.dumps(summarize(source), indent=2))
