# SPDX-License-Identifier: GPL-2.0-or-later
"""Independent normalization for the scratch LL1130 cube and stage measurements."""

import hashlib
import json
from pathlib import Path
import re

STAGES = ("initial", "changed", "isolated", "rejoined", "deleted")
WINDOWS = ("changed", "down", "up", "deleted", "end")


def require(condition, message):
    if not condition:
        raise ValueError(message)


def identity(value):
    require(isinstance(value, str) and re.fullmatch("[1-9][0-9]{0,19}", value)
            and int(value) < 2**64, "expected nonzero decimal ID")
    return value


def quantize(value):
    require(type(value) in (int, float) and -1e12 <= value <= 1e12, "invalid measurement")
    return round(value * 1000)


def vector(value, size):
    require(isinstance(value, list) and len(value) == size, "bad vector")
    return tuple(map(quantize, value))


def signature(points, size):
    require(isinstance(points, list), "missing channel")
    unique = sorted({vector(point, size) for point in points})
    require(size == 2 or len(unique) == 8, "expected eight distinct cube corners")
    payload = json.dumps(unique, separators=(",", ":")).encode("ascii")
    return hashlib.sha256(payload).hexdigest()


def state(measurements):
    """Pass one independently measured row's measurements object, never a reference."""
    m = measurements
    require(isinstance(m, dict), "missing measurements")
    victim = m["victim_id"]
    box = identity(m["box_id"])
    require(victim is None or identity(victim) != box, "deletion target is survivor")
    require(type(m["enabled"]) is bool, "missing native group state")
    x = quantize(m["x"])
    require(m["x"] >= 0, "expected absolute X")
    return dict(transform=str(x), material=",".join(map(str, vector(m["rgb"], 3))),
                light=str(quantize(m["intensity"])), camera=str(quantize(m["fov"])),
                group=identity(m["group_id"]) + ":" + str(int(m["enabled"])),
                owner=victim, asset=box, mesh=signature(m["positions"], 3),
                uv2=signature(m["uv2"], 2))


def unique(pairs):
    result = dict(pairs)
    require(len(result) == len(pairs), "duplicate key")
    return result


def source_states(folder, ms):
    """Verify all five native source snapshots before emitting verify.py's three states."""
    states = {}
    fixed = None
    for index, (stage, end) in enumerate(zip(STAGES, WINDOWS), 1):
        path = Path(folder) / f"source{index}.json"
        row = json.loads(path.read_bytes(), object_pairs_hook=unique)
        require(row["stage"] == stage and type(row["ms"]) is int
                and ms[stage] <= row["ms"] < ms[end], f"source outside {stage}")
        m = row["measurements"]
        current = states[stage] = state(m)
        ids = tuple(identity(row[k]) for k in ("delete_target", "light_id", "camera_id"))
        require(len(set((*ids, current["asset"]))) == 4, "probe objects overlap")
        require(current["owner"] == (None if stage == "deleted" else ids[0]), "victim mismatch")
        stable = (ids, m["group_id"], current["asset"], current["mesh"], current["uv2"])
        if fixed is None:
            fixed = stable
        require(stable == fixed, f"probe identity or mesh drift at {stage}")
    for field in ("transform", "material", "light", "camera", "group"):
        require(states["initial"][field] != states["changed"][field], f"no source {field} edit")
    isolated = states["isolated"]
    require(isolated["transform"] != states["changed"]["transform"]
            and isolated == dict(states["changed"], transform=isolated["transform"]), "isolation drift")
    require(states["rejoined"] == isolated, "source reconnect drift")
    require(states["deleted"] == dict(isolated, owner=None), "source deletion drift")
    return {key: states[key] for key in STAGES[:3]}
