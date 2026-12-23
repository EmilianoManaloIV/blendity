# SPDX-License-Identifier: GPL-2.0-or-later
"""Executed inside the Unreal Python tick, after writing the native snapshot."""
import hashlib
import json
import math


def unreal_measurements(raw, selector):
    values = {}
    for key, name in (("box", "box_id"), ("victim", "victim_id"), ("color", "rgb"),
                      ("point", "intensity")):
        if key in raw:
            values[name] = raw[key]
    if "yCm" in raw:
        values["x"] = abs(raw["yCm"]) / 100
    if raw.get("aspect", 0) > 0 and 0 < raw.get("horizontal", 0) < 180:
        half = math.radians(raw["horizontal"]) / 2
        values["fov"] = math.degrees(2 * math.atan(math.tan(half) / raw["aspect"]))
    for key, flag in raw.get("groups", {}).items():
        if key == selector and type(flag) is bool:
            values.update(group_id=key, enabled=flag)
    if raw.get("cm"):
        # UE X,Y,Z = glTF Z,-X,Y in centimetres.
        values["positions"] = [[-y / 100, z / 100, x / 100] for x, y, z in raw["cm"]]
        channels = raw.get("channels")
        if type(channels) is float and channels.is_integer():
            channels = int(channels)
        if type(channels) is int and channels >= 0 and "channel1" in raw:
            if len(raw["channel1"]) == (len(raw["cm"]) if channels >= 2 else 0):
                values["uv2"] = raw["channel1"]
    return values


def publish_unreal(folder):
    for step in range(1, 6):
        target = folder / f"unreal{step}.json"
        if target.exists():
            continue
        path = folder / f"unreal-native{step}.json"
        if not path.is_file():
            return
        row = json.loads(path.read_text(encoding="utf-8"))
        raw = row["native"]
        # Unreal JSON numbers may serialize integral counters as doubles.
        for key in ("ms", "seq", "messages", "vertices", "objects", "skyCount"):
            if type(row.get(key)) is float and row[key].is_integer():
                row[key] = int(row[key])
        source = folder / "source1.json"
        selector = None
        if source.exists():
            selector = json.loads(source.read_text(encoding="utf-8"))["measurements"]["group_id"]
        row["measurements"] = unreal_measurements(raw, selector)
        if raw.get("control"):
            row["local"] = hashlib.sha256(raw["control"].encode("utf-8")).hexdigest()
        tmp = target.with_suffix(".tmp")
        with tmp.open("x", encoding="utf-8") as out:
            json.dump(row, out, allow_nan=False)
        tmp.replace(target)
        return
