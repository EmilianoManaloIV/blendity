# SPDX-License-Identifier: GPL-2.0-or-later
"""Volume group snapshots. No gameplay dispatch or asset lookup."""
import hashlib
import json
import math
import re

KEY = "blendity_vg1"


def require(ok):
    if not ok:
        raise ValueError("invalid vg1 snapshot")


def identity(value, zero=False):
    require(isinstance(value, str) and re.fullmatch(r"0|[1-9][0-9]{0,19}", value))
    require(int(value) < 2**64 and (zero or value != "0"))
    return value


def text(value, limit):
    require(isinstance(value, str) and "\0" not in value and len(value.encode()) <= limit)
    return value


def integer(value, low=-2**31, high=2**31-1):
    require(type(value) is int and low <= value <= high)
    return value


def number(value):
    require(type(value) in (float, int) and math.isfinite(value))
    return value


def vector(values, size):
    require(isinstance(values, list) and len(values) == size)
    return list(map(number, values))


def effect(record):
    require(record.keys() == {"id", "label", "key", "purpose", "version", "fields"})
    text(record["label"], 256)
    require(re.fullmatch(r"[A-Za-z0-9_.:-]*", text(record["key"], 128)))
    require(re.fullmatch(r"[A-Za-z_][A-Za-z_0-9]{0,63}", text(record["purpose"], 64)))
    integer(record["version"], 1, 2**32-1)
    fields = record["fields"]
    require(isinstance(fields, dict) and len(fields) <= 64)
    for name, field in fields.items():
        require(re.fullmatch(r"[A-Za-z_][A-Za-z_0-9]{0,63}", name))
        require(field.keys() == {"type", "value"})
        kind, value = field["type"], field["value"]
        if kind == "bool":
            require(type(value) is bool)
        elif kind == "int":
            integer(value)
        elif kind == "number":
            number(value)
        else:
            require(kind == "string")
            text(value, 1024)
    return identity(record["id"])


def settings(data):
    require(data.keys() == {"group", "seq", "count", "name", "enabled", "priority", "weight",
                            "distance", "transition", "mask", "actors", "cameras", "listeners",
                            "color", "profiles", "effects"})
    text(data["name"], 1 << 20)
    for key in ("enabled", "actors", "cameras", "listeners"):
        require(type(data[key]) is bool)
    integer(data["priority"])
    integer(data["mask"], 0, 2**32-1)
    require(0 <= number(data["weight"]) <= 1)
    require(number(data["transition"]) >= 0 and number(data["distance"]) >= 0)
    require(all(0 <= x <= 1 for x in vector(data["color"], 4)))
    profiles, effects = data["profiles"], data["effects"]
    require(isinstance(profiles, list) and isinstance(effects, list))
    require(len(profiles) <= 65535 and all(text(key, 1 << 20) for key in profiles) and len(set(profiles)) == len(profiles))
    ids = set(map(effect, effects))
    require(len(ids) == len(effects) and ids.issubset(profiles))


def member(item, objects, triggers):
    oid = int(identity(item["owner"]))
    obj = objects(oid)
    require(obj is not None and type(item["enabled"]) is bool)
    shape = item["shape"]
    part = identity(item["part"], shape != "part")
    require(shape == "part" or part == "0")
    keys = {"owner", "id", "enabled", "part", "source", "shape"}
    if shape in ("part", "all"):
        require(item.keys() == keys)
        if oid not in triggers:
            ac = json.loads(obj["blendity_collider"])
            require(ac["v"] == 2 and ac["op"] == "set" and ac["id"] == oid)
            triggers[oid] = ac["source"], {p["part"] for p in ac["parts"] if p["trigger"] is True}
        source, parts = triggers[oid]
        require(identity(item["source"]) == source and parts and (shape == "all" or part in parts))
    else:
        identity(item["source"], True)
        local = vector(item["local"], 16)
        require(local[3::4] == [0, 0, 0, 1])
        if shape == "box":
            require(item.keys() == keys | {"local", "half"})
            require(min(vector(item["half"], 3)) > 0)
        else:
            require(shape == "convex" and item.keys() == keys | {"local", "vertices"})
            vertices = item["vertices"]
            require(isinstance(vertices, list) and 4 <= len(vertices) <= 65535)
            for point in vertices:
                vector(point, 3)
    return oid


def encode(data):
    return json.dumps(data, ensure_ascii=False, separators=(",", ":"), allow_nan=False)


def fingerprint(header, members):
    """A saved subset alone cannot tell whether another owner disappeared offline."""
    ordered = sorted(members, key=lambda item: item["id"])
    return hashlib.sha256(encode([header, ordered]).encode()).hexdigest()


class Receiver:
    def __init__(self, get_object):
        self.get = get_object
        self.reset()

    def reset(self):
        self.sequences = {}
        self.pending = None
        self.by_owner = {}
        self.owners = {}
        self.fingerprints = {}

    def _write(self, oid):
        obj = self.get(oid)
        groups = self.by_owner.get(oid)
        if not groups:
            self.by_owner.pop(oid, None)
        if obj is None:
            return
        if groups:
            obj[KEY] = encode({"version": 1, "groups": list(groups.values()),
                               "complete": {gid: self.fingerprints[gid] for gid in groups}})
        elif KEY in obj:
            del obj[KEY]

    def _drop(self, gid):
        # _write can discover another deletion and recursively invalidate shared owners.
        # Detach the entire group before resolving any Blender objects.
        self.fingerprints.pop(gid, None)
        owners = self.owners.pop(gid, ())
        for oid in owners:
            del self.by_owner[oid][gid]
        for oid in owners:
            self._write(oid)

    def invalidate(self, oid, collider_only=False):
        # A replacement can reuse the same ID before the final chunk arrives.
        if self.pending is not None:
            _, _, members, _ = self.pending
            if any(isinstance(m, dict) and m.get("owner") == str(oid)
                   and (not collider_only or m.get("shape") in ("part", "all")) for m in members):
                self.pending = None
        for gid, group in list(self.by_owner.get(oid, {}).items()):
            if not collider_only or any(m["shape"] in ("part", "all") for m in group["members"]):
                self._drop(gid)

    def accept(self, msg):
        try:
            self._receive(msg)
        except (AttributeError, KeyError, TypeError, ValueError, OverflowError) as exc:
            self.pending = None
            raise ValueError("invalid or unresolved vg1 group") from exc

    def _receive(self, msg):
        gid = identity(msg["group"])
        seq = int(identity(msg["seq"]))
        size = getattr(msg, "wire_bytes", None)
        if size is None:
            size = len(encode(msg).encode())
        require(size <= 1 << 20 and msg["t"] == "vg1")
        op = msg["op"]
        if seq <= self.sequences.get(gid, 0):
            if self.pending is None:
                return
            require(seq == self.sequences[gid] and op == "set" and msg["index"] != 0)
        else:
            self.pending = None
        if op != "set":
            require(op in ("remove", "unavailable") and msg.keys() == {"t", "group", "op", "seq"})
            if seq > self.sequences.get(gid, 0):
                self.pending = None
                self.sequences[gid] = seq
                self._drop(gid)
            return
        count = integer(msg["count"], 1, 256)
        index = integer(msg["index"], 0, count-1)
        data = {k: v for k, v in msg.items() if k not in ("t", "op", "members", "index")}
        settings(data)
        items = msg["members"]
        require(isinstance(items, list) and (items or count == 1))
        if index == 0:
            self.sequences[gid] = seq
            self._drop(gid)
            self.pending = (data, 0, [], 0)
        require(self.pending is not None)
        header, expected, members, total = self.pending
        require(header == data and expected == index and total + size <= 16 << 20)
        require(len(members) + len(items) <= 65535)
        members.extend(items)
        if index + 1 < count:
            self.pending = (header, index + 1, members, total + size)
            return
        self.pending = None
        ids, triggers, subsets = set(), {}, {}
        for item in members:
            mid = identity(item["id"])
            require(mid not in ids)
            ids.add(mid)
            oid = member(item, self.get, triggers)
            subsets.setdefault(oid, []).append(item)
        del data["count"]
        # Shared settings are copied to every Blender owner. Bound that
        # expansion separately from the wire budget before writing any copy.
        require(len(encode(data).encode()) * len(subsets) <= 16 << 20)
        if not subsets:
            return
        self.fingerprints[gid] = fingerprint(data, members)
        self.owners[gid] = set(subsets)
        for oid, subset in subsets.items():
            self.by_owner.setdefault(oid, {})[gid] = dict(data, members=subset)
            self._write(oid)
