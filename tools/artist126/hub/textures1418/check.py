# SPDX-License-Identifier: GPL-2.0-or-later
"""Read retained Godot 4.7.2 room logs. A quiet log cannot establish process exit."""
import argparse
import hashlib
import json
from pathlib import Path
import re

LOGS = {
    "single": {"live": "godot.log", "offline": "offline.log"},
    "four": {"live": "godot-live.log", "offline": "godot-offline.log", "clean": "godot-clean.log"},
}
VERSION = "Godot Engine v4.7.2.stable.official.ed1daf0bf - https://godotengine.org"
DEVICE = re.compile(r"OpenGL API [0-9]+\.[0-9]+(?:\.[0-9]+)?(?: \S.*)?"
                    r" - Compatibility - Using Device: \S.* - \S.*")
LEAK = re.compile(r"ERROR: Texture with GL ID of ([0-9]+): leaked ([0-9]+) bytes\.")
ORIGIN = "at: ~Utilities (drivers/gles3/storage/utilities.cpp:82)"
SKY_BYTES = sum(4 * (1 << level)**2 for level in range(9))


def inspect(path):
    data = path.read_bytes()
    lines = [line.strip() for line in data.decode("utf-8-sig").splitlines() if line.strip()]
    if len(lines) < 2 or lines[0] != VERSION or not DEVICE.fullmatch(lines[1]):
        raise ValueError("expected official Godot 4.7.2 Compatibility log")
    allocations = {}
    unexpected = []
    i = 2
    while i < len(lines):
        match = LEAK.fullmatch(lines[i])
        if match and i + 1 < len(lines) and lines[i + 1] == ORIGIN:
            texture, size = map(int, match.groups())
            if texture in allocations or not texture or not size:
                raise ValueError("duplicate or invalid allocation")
            allocations[texture] = size
            i += 2
        else:
            unexpected.append(lines[i])
            i += 1
    ids = sorted(allocations)
    pair = len(ids) == 2 and ids[1] == ids[0] + 1 and all(v == SKY_BYTES for v in allocations.values())
    return dict(sha256=hashlib.sha256(data).hexdigest(), device=lines[1], allocations=allocations,
                reported_bytes=sum(allocations.values()), adjacent_pair_349524=pair,
                unexpected_count=len(unexpected), first_unexpected=next(iter(unexpected), None),
                status="review" if unexpected else "leak" if ids else "quiet")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("layout", choices=LOGS)
    parser.add_argument("roots", type=Path, nargs="+")
    args = parser.parse_args(argv)
    code = 0
    for root in args.roots:
        for phase, filename in LOGS[args.layout].items():
            path = root / filename
            try:
                row = inspect(path)
            except (OSError, ValueError) as error:
                row = dict(status="review", error=str(error))
            print(json.dumps(dict(path=str(path), phase=phase, **row)))
            code = max(code, {"quiet": 0, "leak": 1, "review": 2}[row["status"]])
    return code


if __name__ == "__main__":
    raise SystemExit(main())
