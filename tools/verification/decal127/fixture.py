# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate small normal Live Link snapshots for disposable native projects."""
import json
from pathlib import Path
import struct
import sys
import zlib


def packet(header, payload=b""):
    if payload:
        header = dict(header, bin=len(payload))
    return json.dumps(header, separators=(",", ":")).encode() + b"\n" + payload


def png(side, overlay, moved):
    def chunk(name, data):
        return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))

    def pixel(x, y):
        # Asymmetry exposes either axis flipping. A half-transparent border tests straight alpha.
        if moved:
            x = side - x - 1
        if side == 16 and 2 <= x < 6 and 2 <= y < 8:
            return (240, 16, 12, 255)
        if side == 16 and 6 <= x < 9 and 5 <= y < 8:
            return (20, 180, 240, 128) if overlay else (30, 110, 150, 255)
        return (240, 16, 12, 0) if overlay else (40, 40, 60, 255)

    rows = b"".join(b"\0" + bytes(c for x in range(side) for c in pixel(x, y)) for y in range(side))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">2I5B", side, side, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def mesh(overlay, moved=False):
    # Two joined strips, the second bends away. The decal follows both faces with a small offset.
    data = bytearray()
    views, accessors = [], []

    def access(values, kind, integer=False):
        n = len(values[0])
        block = b"".join(struct.pack("<" + ("I" if integer else "f") * n, *v) for v in values)
        views.append(dict(buffer=0, byteOffset=len(data), byteLength=len(block)))
        data.extend(block)
        accessors.append(dict(bufferView=len(views) - 1, componentType=5125 if integer else 5126,
                              count=len(values), type=kind))
        return len(accessors) - 1

    offset = .002 if overlay else 0
    travel = .25 if moved else 0
    points = [(x, y + travel, offset - .5 * max(x, 0)) for y in (0, 1) for x in (-1, 0, 1)]
    uv = [((x + 1) / 2, 1 - y) for y in (0, 1) for x in (-1, 0, 1)]
    attrs = dict(POSITION=access(points, "VEC3"), TEXCOORD_0=access(uv, "VEC2"),
                 NORMAL=access([(0, 0, 1)] * 6, "VEC3"), _VERT=access([(i,) for i in range(6)], "SCALAR"))
    if not overlay:
        attrs["TEXCOORD_1"] = access([(.1 + u * .8, .1 + v * .8) for u, v in uv], "VEC2")
    idx = access([(i,) for i in (0, 1, 3, 3, 1, 4, 1, 2, 4, 4, 2, 5)], "SCALAR", True)
    primitive = dict(attributes=attrs, indices=idx, extras=dict(slot=0))
    doc = dict(asset=dict(version="2.0"), buffers=[dict(byteLength=len(data))], bufferViews=views,
               accessors=accessors, meshes=[dict(primitives=[primitive])])
    header = json.dumps(doc, separators=(",", ":")).encode()
    header += b" " * (-len(header) % 4)
    return (struct.pack("<5I", 0x46546c67, 2, len(data) + len(header) + 28, len(header), 0x4e4f534a)
            + header + struct.pack("<2I", len(data), 0x004e4942) + data)


def texture(key, moved=False):
    size = 8 if key == 3 else 16
    return packet(dict(t="texture", key=key, format="png", name="Decal" + str(key), width=size,
                       height=size, non_color=False), png(size, key == 1, moved))


def material(key, image=None):
    gltf = dict(alphaMode="BLEND" if key == 1 else "OPAQUE", doubleSided=False,
                pbrMetallicRoughness=dict(baseColorFactor=[1, 1, 1, 1], metallicFactor=.2, roughnessFactor=.6))
    return packet(dict(t="material", key=key, name="Surface" + str(key), gltf=gltf,
                       maps={"Base Map": dict(texture=image or key, non_color=False)}))


def geometry(key, moved=False):
    return packet(dict(t="mesh", id=key, verts=6, topology=key), mesh(key == 1, moved))


def files():
    start = packet(dict(t="sync", objects=3, scene="DecalFixture"))
    for key, name in enumerate(("Wrapped", "Projected", "Other"), 1):
        start += material(key) + texture(key)
        start += packet(dict(t="object", id=key, kind="mesh", name=name, materials=[key], parent=0,
                             position=[4 if key == 3 else 0, 0, 0], rotation=[0, 0, 0, 1], scale=[1, 1, 1]))
    start += packet(dict(t="sync_end", baseMeshes=3))
    for key in (1, 2, 3):
        start += geometry(key)
    return {"place.bin": start, "move.bin": geometry(1, True) + texture(4, True) + material(2, 4),
            "remove.bin": packet(dict(t="delete", id=1)) + material(2, 3)}


if __name__ == "__main__":
    target = Path(sys.argv[1]).resolve(strict=True)
    for name, raw in files().items():
        (target / name).write_bytes(raw)
