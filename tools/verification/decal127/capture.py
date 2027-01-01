# SPDX-License-Identifier: GPL-2.0-or-later
"""Read one saved Live Link snapshot and two deltas without transforming their bytes."""
from io import BytesIO
import json
from pathlib import Path
import sys

from fixture import png


def frames(data):
    source = BytesIO(data)
    while line := source.readline():
        header = json.loads(line)
        size = header.get("bin", 0)
        if not isinstance(size, int) or not 0 <= size <= 128 * 1024 * 1024:
            raise ValueError("invalid frame size")
        payload = source.read(size)
        if len(payload) != size:
            raise ValueError("truncated frame")
        yield header, payload


def restored_material(commands, host):
    # Follow the final slot assignment. A removal can replace the material key.
    slots = []
    materials = {}
    textures = {}
    for messages in commands.values():
        for frame, payload in messages:
            if frame["t"] == "object" and frame["id"] == host:
                slots = frame["materials"]
            elif frame["t"] == "material":
                materials[frame["key"]] = frame
            elif frame["t"] == "texture":
                textures[frame["key"]] = payload
    if len(slots) != 1:
        raise ValueError("Expected one host material")
    material = materials[slots[0]]
    pbr = material["gltf"]["pbrMetallicRoughness"]
    restored = dict(name=material["name"], color=pbr["baseColorFactor"],
                    metallic=pbr["metallicFactor"], roughness=pbr["roughnessFactor"])
    maps = material.get("maps", {})
    if maps:
        # Only the synthetic fixture has a known uniform original image.
        if set(maps) != {"Base Map"} or textures.get(maps["Base Map"]["texture"]) != png(8, False, False):
            return None
        restored.update(side=8, rgba=[40, 40, 60, 255])
    return restored


def stage(root, wire):
    packets = {}
    commands = {}
    for name in ("place.bin", "move.bin", "remove.bin"):
        packets[name] = (wire / name).read_bytes()
        commands[name] = list(frames(packets[name]))
    messages = commands["place.bin"]
    objects = {m["name"]: m["id"] for m, _ in messages if m.get("t") == "object"}
    names = ("Decal mark", "Plaque") if "Plaque" in objects else ("Decal Arrow", "Cube")
    if "Plaque" in objects and set(objects) != {"Wall", "Decal mark", "Plaque"}:
        raise ValueError("Unexpected projector or missing scene object")
    if not set(names) <= objects.keys():
        raise ValueError("Missing named decal or hosting mesh")
    if not any(m.get("t") == "sync_end" for m, _ in messages):
        raise ValueError("Incomplete snapshot")
    for key in names:
        if not any(m.get("t") == "mesh" and m.get("id") == objects[key] and raw for m, raw in messages):
            raise ValueError("Missing geometry for " + key)
    meta = {"overlay": objects[names[0]], "host": objects[names[1]],
            "counts": [len(commands[name]) for name in packets]}
    restored = restored_material(commands, meta["host"])
    if restored:
        meta["restored"] = restored
    print("Capture", meta, flush=True)
    for name, data in packets.items():
        (root / name).write_bytes(data)
    if "Plaque" in objects:
        (root / "plaque.fixture").touch()
    (root / "capture.json").write_text(json.dumps(meta))
    (root / "capture.txt").write_text(" ".join(str(i) for i in meta["counts"]))


if __name__ == "__main__":
    stage(Path(sys.argv[1]).resolve(strict=True), Path(sys.argv[2]).resolve(strict=True))
