# SPDX-License-Identifier: GPL-2.0-or-later
"""Replay a doorway and a folded organic surface through the 1640 native observers."""
import json
import math
from pathlib import Path
import struct
import sys

import capture
import fixture

SIDE = 16


def surface(key, moved):
    # An open doorway with a bent return. The other host is a folded, ridged patch.
    def point(i, j):
        x, y = i / 8 - 1, j / 8
        if key == 1 and moved:
            y += .25
        if key == 2:
            z = .23 * math.cos(5 * x + y) + .09 * math.sin(9 * y - x)
        else:
            z = -.5 * max(x, 0) - .4 * max(y - 1.5, 0)
        if key == 1:
            z += .002
        return x, y, z

    points, uv, normals, indices = [], [], [], []
    for j in range(SIDE):
        for i in range(SIDE):
            row = j + 2 if moved else j
            if key != 2 and 5 <= i < 11 and row < 11:
                continue
            if key == 1 and not 3 <= j < 12:
                continue
            for triangle in (((i, j), (i + 1, j), (i, j + 1)),
                             ((i, j + 1), (i + 1, j), (i + 1, j + 1))):
                a, b, c = [point(*p) for p in triangle]
                u, v = [tuple(x - y for x, y in zip(p, a)) for p in (b, c)]
                n = tuple(u[k - 2] * v[k - 1] - u[k - 1] * v[k - 2] for k in range(3))
                length = math.sqrt(sum(x * x for x in n))
                normals.extend([tuple(x / length for x in n)] * 3)
                points.extend((a, b, c))
                if key == 1:
                    uv.extend((x / SIDE, 1 - (y - 3) / 9) for x, y in triangle)
                else:
                    uv.extend((x / SIDE, 1 - y / SIDE) for x, y in triangle)
                indices.extend((k,) for k in range(len(points) - 3, len(points)))
    return points, uv, normals, indices


def geometry(key, moved=False):
    # Keep the original receiver fixture's GLB layout and replace its six-vertex payload.
    template = fixture.mesh(key == 1)
    size = struct.unpack_from("<I", template, 12)[0]
    doc = json.loads(template[20:20 + size])
    points, uv, normals, indices = surface(key, moved)
    streams = [points, uv, normals, indices]
    if key != 1:
        streams.append([(.1 + u * .8, .1 + v * .8) for u, v in uv])
    streams.append(indices)
    data = bytearray()
    for view, accessor, values in zip(doc["bufferViews"], doc["accessors"], streams):
        fmt = "<" + ("I" if accessor["componentType"] == 5125 else "f") * len(values[0])
        block = b"".join(struct.pack(fmt, *value) for value in values)
        view.update(byteOffset=len(data), byteLength=len(block))
        accessor["count"] = len(values)
        data.extend(block)
    doc["buffers"][0]["byteLength"] = len(data)
    header = json.dumps(doc, separators=(",", ":")).encode()
    header += b" " * (-len(header) % 4)
    glb = (struct.pack("<5I", 0x46546c67, 2, len(data) + len(header) + 28, len(header), 0x4e4f534a)
           + header + struct.pack("<2I", len(data), 0x004e4942) + data)
    print("mesh", key, "moved", moved, "triangles", len(indices) // 3)
    return fixture.packet(dict(t="mesh", id=key, verts=len(points), topology=key), glb)


def files():
    for name, raw in fixture.files().items():
        frames = []
        for header, payload in capture.frames(raw):
            if header["t"] == "mesh":
                frames.append(geometry(header["id"], name == "move.bin"))
                continue
            if header["t"] == "object":
                key = header["id"]
                header["name"] = ("Decal mark", "Plaque", "Wall")[key - 1]
                header["position"] = [-3 if key == 2 else 0, 0, 0]
            frames.append(fixture.packet(header, payload))
        yield name, b"".join(frames)


if __name__ == "__main__":
    target = Path(sys.argv[1]).resolve()
    target.mkdir()
    for name, data in files():
        (target / name).write_bytes(data)
