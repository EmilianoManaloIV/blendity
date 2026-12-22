# SPDX-License-Identifier: GPL-2.0-or-later
"""Validate owner snapshots without converting the saved glTF coordinate system."""
import json
import math
import re
import struct

_BASE = {"t", "v", "id", "seq", "op"}
_COMMON = {"part", "shape", "center", "rotation", "material", "trigger", "layer", "mask"}
_GEOMETRY = {"box": {"size"}, "sphere": {"radius"}, "capsule": {"radius", "height"},
             "hull": {"vertices", "triangles"}}
_EPS = 1e-6


def _require(ok):
    if not ok:
        raise ValueError("invalid colliderSet, reconnect for a fresh sync")


def _decimal(value):
    _require(isinstance(value, str) and re.fullmatch(r"0|[1-9][0-9]{0,19}", value))
    _require(1 <= int(value) < 2**64)
    return int(value)


def _number(value):
    _require(type(value) in (int, float) and abs(value) <= 1e6)
    # Match the model's float predicates, while storing the original wire numbers.
    return struct.unpack("f", struct.pack("f", value))[0]


def _vector(value, length=3):
    _require(isinstance(value, list) and len(value) == length)
    return tuple(map(_number, value))


def _hull(part):
    points, faces = part["vertices"], part["triangles"]
    _require(isinstance(points, list) and 4 <= len(points) <= 64)
    _require(isinstance(faces, list) and len(faces) == 2 * len(points) - 4)
    points = list(map(_vector, points))
    for i, v in enumerate(points):
        _require(all(math.dist(v, u) > _EPS for u in points[:i]))

    edges = set()
    for face in faces:
        _require(isinstance(face, list) and len(face) == 3)
        _require(all(type(i) is int and 0 <= i < len(points) for i in face))
        a, b, c = (points[i] for i in face)
        x, y, z = (b[i] - a[i] for i in range(3))
        u, v, w = (c[i] - a[i] for i in range(3))
        nx, ny, nz = y*w-z*v, z*u-x*w, x*v-y*u
        length = math.hypot(nx, ny, nz)
        _require(length > _EPS * max(math.dist(a, b), math.dist(b, c), math.dist(c, a)))
        distances = [nx*(px-a[0]) + ny*(py-a[1]) + nz*(pz-a[2]) for px, py, pz in points]
        _require(max(distances) <= _EPS * length and min(distances) < -_EPS * length)
        for edge in zip(face, face[1:] + face[:1]):
            _require(edge not in edges)
            edges.add(edge)
    _require(all((j, i) in edges for i, j in edges))
    reached = {0}
    while True:
        more = {j for i, j in edges if i in reached} - reached
        if not more:
            break
        reached.update(more)
    _require(len(reached) == len(points))


def _part(p):
    _require(isinstance(p, dict) and isinstance(p.get("shape"), str))
    shape = p["shape"]
    _require(shape in _GEOMETRY and p.keys() == _COMMON | _GEOMETRY[shape])
    _require(type(p["trigger"]) is bool and isinstance(p["material"], str) and "\0" not in p["material"])
    p["material"].encode("utf-8")
    _require(type(p["layer"]) is int and 0 <= p["layer"] < 32)
    _require(type(p["mask"]) is int and 0 <= p["mask"] < 2**32)
    _vector(p["center"])
    q = _vector(p["rotation"], 4)
    _require(abs(sum(n*n for n in q) - 1) < 1e-4)
    if shape == "box":
        _require(min(_vector(p["size"])) >= 0.002)
    elif shape == "hull":
        _hull(p)
    else:
        radius = _number(p["radius"])
        _require(radius >= 0.001)
        if shape == "capsule":
            _require(_number(p["height"]) > 2 * radius)
    return _decimal(p["part"])


def snapshot(msg, previous, attachment):
    """Return (sequence, canonical JSON) for a new valid event, None for a replay."""
    _require(not attachment and _BASE <= msg.keys() and msg["t"] == "colliderSet")
    _require(type(msg["v"]) is int and msg["v"] == 2)
    _require(type(msg["id"]) is int and 0 < msg["id"] < 2**53)
    seq = _decimal(msg["seq"])
    if previous and seq < previous[0]:
        return None
    if msg["op"] == "set":
        _require(msg.keys() == _BASE | {"parts", "source", "motion"})
        _decimal(msg["source"])
        _require(msg["motion"] in ("moving", "static"))
        _require(isinstance(msg["parts"], list) and 1 <= len(msg["parts"]) <= 64)
        last = 0
        for part in msg["parts"]:
            current = _part(part)
            _require(current > last)
            last = current
        _require(msg["motion"] == "static" or any(not p["trigger"] for p in msg["parts"]))
    elif msg["op"] == "unavailable":
        _require(msg.keys() == _BASE | {"reason"} and isinstance(msg["reason"], str))
        _require(re.fullmatch(r"[a-zA-Z0-9_-]{1,64}", msg["reason"]))
    else:
        _require(msg["op"] == "remove" and msg.keys() == _BASE)
    record = json.dumps(msg, separators=(",", ":"), sort_keys=True, ensure_ascii=False)
    if previous and seq == previous[0]:
        _require(record == previous[1])
        return None
    return seq, record
