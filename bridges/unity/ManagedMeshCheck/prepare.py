# SPDX-License-Identifier: GPL-2.0-or-later
"""Build loopback frames for ReplayTests.SharedWallSurvivesInterruptedTransfer."""

import argparse
import json
from pathlib import Path
import shutil
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools" / "verification"))
import room127
sys.path.pop(0)


def wall_glb(mesh, width):
    # GlbReader mirrors X and reverses winding when converting back to Unity axes.
    points = [(-x * width / 3, y, z) for x, y, z in mesh.vertices]
    vertices = b"".join(struct.pack("<3f", *p) for p in points)
    indices = b"".join(struct.pack("<6H", a, c, b, a, d, c) for a, b, c, d in mesh.faces)
    data = vertices + indices
    doc = dict(asset=dict(version="2.0"), buffers=[dict(byteLength=len(data))],
               bufferViews=[dict(buffer=0, byteLength=len(vertices)),
                            dict(buffer=0, byteOffset=len(vertices), byteLength=len(indices))],
               accessors=[dict(bufferView=0, componentType=5126, count=len(points), type="VEC3",
                               min=list(map(min, zip(*points))), max=list(map(max, zip(*points)))),
                          dict(bufferView=1, componentType=5123, count=len(indices) // 2, type="SCALAR")],
               meshes=[dict(primitives=[dict(attributes=dict(POSITION=0), indices=1)])])
    header = json.dumps(doc, separators=(",", ":")).encode()
    header += b" " * (-len(header) % 4)
    return (struct.pack("<4sIII4s", b"glTF", 2, 28 + len(header) + len(data), len(header), b"JSON")
            + header + struct.pack("<I4s", len(data), b"BIN\0") + data)


def frame(**fields):
    return json.dumps(fields, separators=(",", ":")).encode() + b"\n"


def prepare(directory):
    directory.mkdir()
    # Keep the opt-in test out of the ordinary replay suite, which checks every result.
    here = Path(__file__).resolve().parent
    package = directory / "com.blendity.livelink"
    shutil.copytree(here.parent / package.name, package)
    for name in ("ManagedMeshProof.cs", "ManagedMeshProof.cs.meta"):
        shutil.copyfile(here / name, package / "Tests" / "Editor" / name)
    room = room127.prepare(directory / "room")
    walls = [o for o in room["objects"] if o["mesh"] == 0]
    if [o["id"] for o in walls] != list(range(10, 16)):
        raise ValueError("Expected C5 wall placements 10 through 15")
    wall = room127.geometry()[0]

    def mesh(uid, width, mode="follow"):
        data = wall_glb(wall, width)
        return frame(t="mesh", id=uid, meshSource="mesh_10", instanceMode=mode,
                     verts=len(wall.vertices), bin=len(data)) + data

    def snapshot(width, modes):
        objects = b"".join(frame(t="object", kind="mesh", active=True,
                              **{key: o[key] for key in ("id", "name", "position", "rotation", "scale")})
                        for o in walls)
        meshes = b"".join(mesh(o["id"], width, modes.get(o["id"], "follow")) for o in walls)
        return frame(t="sync", objects=6) + objects + frame(t="sync_end") + meshes

    modes = {14: "frozen", 15: "unlinked"}
    batches = {"initial": snapshot(3, {}),
               "detach": b"".join(mesh(uid, 3, mode) for uid, mode in modes.items()),
               "first": mesh(10, 4), "second": mesh(10, 5), "retry": snapshot(6, modes),
               "final": mesh(10, 7)}
    # Interrupt inside the GLB, keeping the advertised size intact.
    pending = mesh(10, 6)
    batches["partial"] = pending[:-80]
    for name, data in batches.items():
        with (directory / (name + ".bin")).open("xb") as output:
            output.write(data)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    prepare(parser.parse_args().directory)
