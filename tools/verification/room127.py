# SPDX-License-Identifier: GPL-2.0-or-later
"""Create a new disposable 1.2.7 room or check its original, unedited bindings."""

import argparse
import json
import math
from pathlib import Path
import struct
import sys
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from artist126.room import a126_room_fixture as base
sys.path.pop(0)

HDR = "Assets/room127/studio.hdr"
WALL = "Assets/room127/screen.png"
CEILING = "Assets/room127/glass.png"
PREFAB = Path(__file__).with_name("room127")


def rgba(pixels, alpha):
    rows = [[(*rgb, alpha[(x + y) % 4]) for x, rgb in enumerate(row)]
            for y, row in enumerate(pixels)]
    header = struct.pack(">IIBBBBB", 4, 4, 8, 6, 0, 0, 0)
    return (base.PNG_SIGNATURE + base.png_chunk(b"IHDR", header)
            + base.png_chunk(b"IDAT", zlib.compress(base.png_rows(rows), level=0))
            + base.png_chunk(b"IEND", b""))


def sky():
    # Flat RGBE scanlines at width four. The warm key has linear RGB (8, 6, 4).
    return (b"#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 2 +X 4\n"
            + bytes((128, 96, 64, 132)) + bytes((96, 128, 192, 128)) * 3
            + bytes((128, 112, 96, 126)) * 4)


def solid(name, *boxes):
    vertices, faces = [], []
    for bounds in boxes:
        offset = len(vertices)
        vertices.extend(base.box(*bounds))
        faces.extend(tuple(i + offset for i in face) for face in base.BOX_FACES)
    return base.Mesh(name, vertices, faces, [0] * len(faces))


def geometry():
    # A 6 m square interior. The three front pieces leave a 1.5 x 2.25 m opening.
    depth = (-0.1, 0.1)
    steps, faces = base.extrude_profile(
        ((0, 0), (1.2, 0), (1.2, 0.6), (0.8, 0.6),
         (0.8, 0.4), (0.4, 0.4), (0.4, 0.2), (0, 0.2)), (-0.6, 0.6))
    return [
        solid("Wall", ((-1.5, 1.5), (-1.5, 1.5), depth)),
        solid("Slab", ((-3, 3), depth, (-3, 3))),
        solid("Doorway", ((-3, -0.75), (0, 3), depth),
              ((0.75, 3), (0, 3), depth), ((-0.75, 0.75), (2.25, 3), depth)),
        base.Mesh("Stairs", steps, faces, [0] * len(faces)),
    ]


def placement(uid, name, mesh, material, position, yaw=0, scale=(1, 1, 1)):
    angle = math.radians(yaw) / 2
    return dict(id=uid, name=name, mesh=mesh, material=material, position=position,
                rotation=(0, math.sin(angle), 0, math.cos(angle)), yaw=yaw, scale=scale,
                collider=(3, 3, 0.2) if mesh == 0 else None)


def placements():
    walls = [(-1.5, 3.1, 0), (1.5, 3.1, 0), (-3.1, 1.5, 90),
             (-3.1, -1.5, 90), (3.1, 1.5, -90), (3.1, -1.5, -90)]
    for i, (x, z, yaw) in enumerate(walls):
        yield placement(10 + i, f"Wall {i + 1}", 0, 0, (x, 1.5, z), yaw)
    yield placement(20, "Ceiling", 1, 1, (0, 3.1, 0), scale=(-1, 1, 1))
    yield placement(21, "Floor", 1, 2, (0, -0.1, 0))
    yield placement(22, "Doorway", 2, 2, (0, 0, -3.1))
    yield placement(23, "Stairs", 3, 2, (1.8, 0, 0.5))


def scene(meshes, materials, objects):
    yield "blendity_scene 1"
    yield 'scene "Shared Room 1.2.7"'
    yield "world"
    yield "Source 2"
    yield f'HDRI "{HDR}" 1'
    yield "Strength 1"
    yield "end"
    for i, mat in enumerate(materials):
        yield f'material {i} "{mat["path"]}"'
        yield from mat["records"]
        yield "end"
    for i, mesh in enumerate(meshes):
        yield from mesh.records(i)
    for obj in objects:
        yield f'object {obj["id"]} 0 "{obj["name"]}" 1'
        yield "transform " + base.fields(*obj["position"], *obj["rotation"], *obj["scale"], 0, obj["yaw"], 0)
        for component in base.mesh_components(obj["mesh"], [obj["material"]]):
            yield from component
        if obj["collider"]:
            yield from base.component("Collider", "Shape 0", "Size " + base.fields(*obj["collider"]))
        yield "end"


def lines(records):
    return ("\n".join(records) + "\n").encode()


def fixture():
    files = {WALL: rgba(base.WALL_PIXELS, (0, 255, 255, 255)),
             CEILING: rgba(base.CEILING_PIXELS, (255, 192, 128, 64)), HDR: sky()}
    materials = []
    for name, surface, texture in (("Screen", 1, WALL), ("Glass", 2, CEILING), ("Stone", 0, None)):
        maps = (("Base_Map", texture, 0),) if texture else ()
        mat = base.Material(name, (1, 1, 1), maps)
        records = [*mat.records(), f"Surface_Type {surface}"]
        files[mat.path] = lines(["blendity_material 1", *records])
        materials.append(dict(path=mat.path, surface=surface, texture=texture, records=records))
    meshes, objects = geometry(), list(placements())
    files["room.scene"] = lines(scene(meshes, materials, objects))
    for name in ("Entry.tscn", "Bell.tscn", "project.godot", "Room127Prefab.cs"):
        files["engine/" + name] = lines((PREFAB / name).read_text(encoding="utf-8").splitlines())
    manifest = dict(
        version=1, scene="room.scene", objects=objects, materials=materials,
        meshes=[dict(name=m.name, vertices=len(m.vertices), faces=len(m.faces), slots=m.slots) for m in meshes],
        world=dict(hdri=HDR, strength=1),
        prefab=dict(root="engine/Entry.tscn", child="engine/Bell.tscn", path="Entry/Bell",
                    unity="engine/Room127Prefab.cs", position=[0, 2.6, -3.25]),
        counts=dict(objects=len(objects), meshes=len(meshes), materials=len(materials),
                    walls=sum(o["mesh"] == 0 for o in objects), alpha_maps=2, hdri=1,
                    doorways=1, steps=3, nested_prefabs=1))
    files["room.json"] = lines([json.dumps(manifest, indent=2)])
    return files


def prepare(directory):
    files = fixture()
    directory.mkdir()
    for name, data in files.items():
        path = directory / name
        path.parent.mkdir(exist_ok=True, parents=True)
        with path.open("xb") as output:
            output.write(data)
    return verify(directory)


def verify(directory):
    files = fixture()
    for name, data in files.items():
        path = directory / name
        if path.read_bytes() != data:
            raise ValueError(f"{path} differs from the original room")
    return json.loads(files["room.json"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("prepare", "verify"))
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()
    try:
        action = prepare if args.action == "prepare" else verify
        print(json.dumps(action(args.directory)["counts"]))
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")
