# SPDX-License-Identifier: GPL-2.0-or-later
"""Prepare or verify the public Artist 1.2.6 room in a scratch project."""

import argparse
from dataclasses import dataclass
from itertools import chain
import json
import math
from pathlib import Path
import struct
import sys
import zlib


SCENE = "room.scene"
MANIFEST = "room.json"
CEILING_MAP = "Assets/room/ceiling/albedo.png"
WALL_MAP = "Assets/room/wall/albedo.png"
WALL_NORMAL = "Assets/room/wall/normal.png"
WALL_ROUGHNESS = "Assets/room/wall/roughness.png"
PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"
SIZE = 4
# Rows in image order, from top left. The ceiling has distinct corner marks.
CEILING_PIXELS = (
    ((240, 30, 22), (225, 195, 163), (70, 51, 44), (29, 210, 48)),
    ((188, 158, 127), (70, 51, 44), (225, 195, 163), (188, 158, 127)),
    ((70, 51, 44), (225, 195, 163), (70, 51, 44), (225, 195, 163)),
    ((35, 65, 236), (178, 146, 112), (225, 195, 163), (242, 211, 25)),
)
WALL_PIXELS = (
    ((70, 135, 170), (70, 135, 170), (68, 119, 146), (68, 119, 146)),
    ((85, 157, 186), (85, 157, 186), (72, 138, 171), (72, 138, 171)),
    ((68, 119, 146), (68, 119, 146), (70, 135, 170), (70, 135, 170)),
    ((72, 138, 171), (72, 138, 171), (85, 157, 186), (85, 157, 186)),
)
IMAGES = {
    CEILING_MAP: CEILING_PIXELS,
    WALL_MAP: WALL_PIXELS,
    WALL_NORMAL: (((128, 128, 255),) * SIZE,) * SIZE,
    WALL_ROUGHNESS: (((192, 192, 192),) * SIZE,) * SIZE,
}


def fields(*values):
    return " ".join(format(value, ".9g") if isinstance(value, float) else str(value) for value in values)


def quote(value):
    return json.dumps(value, ensure_ascii=False)


def png_chunk(kind, data):
    crc = zlib.crc32(kind + data)
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", crc)


def png_rows(pixels):
    return b"".join(b"\x00" + bytes(chain.from_iterable(row)) for row in pixels)


def png_header():
    return struct.pack(">IIBBBBB", SIZE, SIZE, 8, 2, 0, 0, 0)


def encode_png(pixels):
    return (PNG_SIGNATURE + png_chunk(b"IHDR", png_header())
            + png_chunk(b"IDAT", zlib.compress(png_rows(pixels), level=0))
            + png_chunk(b"IEND", b""))


def verify_png(path, pixels):
    data = path.read_bytes()
    if not data.startswith(PNG_SIGNATURE):
        raise ValueError(f"{path}: invalid PNG signature")
    chunks = []
    offset = len(PNG_SIGNATURE)
    while offset + 12 <= len(data):
        size, kind = struct.unpack_from(">I4s", data, offset)
        end = offset + 12 + size
        if end > len(data):
            raise ValueError(f"{path}: truncated PNG chunk")
        payload = data[offset + 8:end - 4]
        crc, = struct.unpack_from(">I", data, end - 4)
        if zlib.crc32(kind + payload) != crc:
            raise ValueError(f"{path}: invalid PNG chunk CRC")
        chunks.append((kind, payload))
        offset = end
    if offset != len(data) or [kind for kind, _ in chunks] != [b"IHDR", b"IDAT", b"IEND"]:
        raise ValueError(f"{path}: unexpected PNG chunk layout")
    if chunks[0][1] != png_header() or chunks[2][1]:
        raise ValueError(f"{path}: unexpected PNG header or terminator")
    decoder = zlib.decompressobj()
    expected = png_rows(pixels)
    try:
        actual = decoder.decompress(chunks[1][1], len(expected) + 1)
    except zlib.error as error:
        raise ValueError(f"{path}: invalid PNG compressed rows") from error
    if actual != expected or not decoder.eof or decoder.unused_data:
        raise ValueError(f"{path}: unexpected PNG pixels")


@dataclass(frozen=True)
class Material:
    name: str
    file: str
    color: tuple
    maps: tuple = ()
    unlit: bool = False

    @property
    def path(self):
        return f"Assets/room/materials/{self.file}.mat"

    def records(self):
        yield f"Name {quote(self.name)}"
        yield f"Base_Color {fields(*self.color)}"
        yield "Filter 0"
        yield f"Unlit {int(self.unlit)}"
        for field, path, non_color in self.maps:
            yield f"{field} {quote(path)} {non_color}"


WALL_MAPS = (("Base_Map", WALL_MAP, 0), ("Normal_Map", WALL_NORMAL, 1),
             ("Roughness_Map", WALL_ROUGHNESS, 1))
MATERIALS = (
    Material("Floor", "floor", (0.32, 0.28, 0.24)),
    Material("Room Walls", "walls", (1, 1, 1), WALL_MAPS),
    Material("Office Ceiling", "office-ceiling", (1, 1, 1), (("Base_Map", CEILING_MAP, 0),), True),
    Material("Room Exterior", "exterior", (0.58, 0.62, 0.68)),
    Material("Stair Finish", "stairs", (0.52, 0.25, 0.1)),
    Material("Ramp Finish", "ramp", (0.34, 0.62, 0.25)),
    Material("Room Walls Copy", "walls-copy", (1, 1, 1), WALL_MAPS),
)
EDITABLE_SLOTS = (0, 1, 2, 3, 4, -1)
BAKED_SLOTS = (0, 6, 2, 3, 4, -1)
BOX_FACES = ((0, 1, 2, 3), (4, 7, 6, 5), (0, 3, 7, 4),
             (1, 5, 6, 2), (0, 4, 5, 1), (3, 2, 6, 7))


def box(x, y, z):
    return ((x[0], y[0], z[0]), (x[1], y[0], z[0]),
            (x[1], y[0], z[1]), (x[0], y[0], z[1]),
            (x[0], y[1], z[0]), (x[1], y[1], z[0]),
            (x[1], y[1], z[1]), (x[0], y[1], z[1]))


def extrude_profile(profile, x):
    count = len(profile)
    vertices = [(edge, y, z) for edge in x for z, y in profile]
    faces = [tuple(range(count)), tuple(reversed(range(count, count * 2)))]
    for i in range(count):
        j = (i + 1) % count
        faces.append((j, i, i + count, j + count))
    return vertices, faces


def cross(u, v):
    return (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2],
            u[0] * v[1] - u[1] * v[0])


def dot(u, v):
    return sum(a * b for a, b in zip(u, v))


def face_uvs(points):
    # Match the cube-oriented Blockout projection in blockout_object.cpp.
    normal = tuple(map(sum, zip(*(cross(a, b) for a, b in zip(points, points[1:] + points[:1])))))
    length = math.sqrt(dot(normal, normal))
    normal = tuple(value / length for value in normal)
    if abs(normal[1]) > 0.999:
        u_axis = (-1, 0, 0)
        v_axis = cross(u_axis, normal)
    else:
        u_axis = (normal[2], 0, -normal[0])
        u_length = math.sqrt(dot(u_axis, u_axis))
        u_axis = tuple(value / u_length for value in u_axis)
        v_axis = cross(normal, u_axis)
    return [(dot(point, u_axis), dot(point, v_axis)) for point in points]


@dataclass(frozen=True)
class Mesh:
    name: str
    vertices: tuple
    faces: tuple
    slots: tuple

    def uvs(self):
        return list(chain.from_iterable(face_uvs([self.vertices[i] for i in face]) for face in self.faces))

    def records(self, mesh_id):
        yield f"mesh {mesh_id} {quote(self.name)} 1 {len(self.vertices)} {len(self.faces)}"
        yield from (f"v {fields(*point)}" for point in self.vertices)
        yield from (f"f {len(face)} {fields(*face)}" for face in self.faces)
        yield "angle 40"
        yield from (f"t {fields(*uv)}" for uv in self.uvs())
        yield from (f"g {slot}" for slot in self.slots)
        yield from ("fs 0" for _ in self.faces)
        yield "end"

    def baked_hash(self):
        # Match blockout_mesh_hash for this fixture's flat-shaded text mesh.
        corners = list(chain.from_iterable(self.faces))
        offsets = [0]
        for face in self.faces:
            offsets.append(offsets[-1] + len(face))
        coordinates = list(chain.from_iterable(self.vertices))
        uv_coordinates = list(chain.from_iterable(self.uvs()))
        h = hash_mix(14695981039346656037, len(self.vertices))
        h = mix_array(h, "f", coordinates)
        h = hash_mix(h, len(self.faces))
        h = mix_array(h, "I", offsets)
        h = mix_array(h, "I", corners)
        h = mix_array(h, "f", uv_coordinates)
        h = mix_array(h, "i", self.slots)
        h = mix_array(h, "B", [0] * len(self.faces))
        float_bits, = struct.unpack("<I", struct.pack("<f", 40))
        return hash_mix(hash_mix(h, float_bits), 1)


def hash_mix(h, value):
    h = ((h ^ value) * 1099511628211) & ((1 << 64) - 1)
    return h ^ (h >> 29)


def mix_array(h, kind, values):
    data = struct.pack(f"<{len(values)}{kind}", *values)
    for i in range(0, len(data), 8):
        h = hash_mix(h, int.from_bytes(data[i:i + 8], "little"))
    return h


def room_mesh(name):
    outer = box((-4.25, 4.25), (-0.25, 3.75), (-3.25, 3.25))
    air = box((-4, 4), (0, 3.5), (-3, 3))
    staircase, stair_faces = extrude_profile(
        ((-1.5, 0), (1.5, 0), (1.5, 1.5), (0.5, 1.5),
         (0.5, 1), (-0.5, 1), (-0.5, 0.5), (-1.5, 0.5)), (4.75, 5.75))
    faces = BOX_FACES + tuple(tuple(i + 8 for i in reversed(face)) for face in BOX_FACES)
    faces += tuple(tuple(i + 16 for i in face) for face in stair_faces)
    return Mesh(name, outer + air + tuple(staircase), faces,
                (3,) * 6 + (0, 2, 1, 1, 1, 1) + (4,) * len(stair_faces))


def ramp_mesh():
    vertices, faces = extrude_profile(((-1, 0), (1, 0), (1, 0.75)), (-0.5, 0.5))
    return Mesh("Handmade Ramp", tuple(vertices), tuple(faces), (0,) * len(faces))


def component(kind, *records):
    return (f"component {kind} 1", *records, "end")


def mesh_components(mesh_id, slots):
    return (component("MeshFilter", f"Mesh {mesh_id}"),
            component("MeshRenderer", f"Materials {len(slots)} {fields(*slots)}"))


def blockout_fields(walls_id):
    return (
        "Method 2", "Field_Cell 0.125", "Texture_Scale 1", "Slots_Set 1",
        f"Floor_Material {quote(MATERIALS[0].path)}",
        f"Walls_Material {quote(MATERIALS[walls_id].path)}",
        f"Ceiling_Material {quote(MATERIALS[2].path)}",
        f"Outside_Material {quote(MATERIALS[3].path)}",
        f"Solid_Material {quote(MATERIALS[4].path)}",
    )


def object_records(object_id, parent, name, position, *components, active=1, rotation=(0, 0, 0, 1), euler=(0, 0, 0)):
    yield f"object {object_id} {parent} {quote(name)} {active}"
    yield f"transform {fields(*position, *rotation, 1, 1, 1, *euler)}"
    yield from chain.from_iterable(components)
    yield "end"


def piece_records(room_id, first_id, name_prefix):
    shell = component("BlockoutPiece", "Shape 0", "Room 1", "Size 8 3.5 6",
                      "Wall 0.25", "Floor 0.25", "Ceiling 0.25")
    stairs = component("BlockoutPiece", "Shape 4", "Size 1 1.5 3", "Steps 3", "Fill_Under 1")
    yield from object_records(first_id, room_id, f"{name_prefix}Room Shell", (0, 1.75, 0), shell)
    yield from object_records(first_id + 1, room_id, f"{name_prefix}Staircase", (5.25, 0.75, 0), stairs)


def camera_records(camera_id, name, x):
    angle = math.radians(-20)
    rotation = (math.sin(angle / 2), 0, 0, math.cos(angle / 2))
    camera = component("Camera", "Physical_Camera 0", "Field_Of_View 58",
                       "Clear_Flags 1", "Background 0.05 0.05 0.05")
    yield from object_records(camera_id, 0, name, (x, 1.5, -2.5), camera,
                              rotation=rotation, euler=(-20, 0, 0))


def scene_records(editable, baked, ramp):
    yield "blendity_scene 1"
    yield 'scene "Artist 1.2.6 Room"'
    yield "render\nResolution_X 640\nResolution_Y 360\nView_Transform 0\nend"
    yield "active_camera 40"
    for material_id, material in enumerate(MATERIALS):
        yield f"material {material_id} {quote(material.path)}"
        yield from material.records()
        yield "end"
    for mesh_id, mesh in enumerate((editable, baked, ramp)):
        yield from mesh.records(mesh_id)
    yield from object_records(10, 0, "Editable Room", (0, 0, 0),
                              *mesh_components(0, EDITABLE_SLOTS), component("Blockout", *blockout_fields(1)))
    yield from piece_records(10, 11, "")
    baked_record = component("BlockoutBaked", *blockout_fields(6), 'Pieces_Id "21"',
                             f'Baked_Mesh "{baked.baked_hash()}"')
    yield from object_records(20, 0, "Baked Room", (12, 0, 0),
                              *mesh_components(1, BAKED_SLOTS), baked_record)
    yield from object_records(21, 20, "Blockout Pieces", (0, 0, 0), active=0)
    yield from piece_records(21, 22, "Baked ")
    yield from object_records(30, 0, "Handmade Ramp", (-1.5, 0, 0), *mesh_components(2, (5,)))
    yield from camera_records(40, "Editable Room Camera", 0)
    yield from camera_records(41, "Baked Room Camera", 12)


def manifest_data(room, ramp):
    return {
        "version": 1,
        "scene": SCENE,
        "objects": {
            "editable_room": {"id": 10, "name": "Editable Room", "mesh": 0, "staircase_id": 12},
            "baked_room": {"id": 20, "name": "Baked Room", "mesh": 1, "pieces_id": 21, "staircase_id": 23},
            "handmade_ramp": {"id": 30, "name": "Handmade Ramp", "mesh": 2},
        },
        "meshes": {
            "0": {"face_slots": room.slots, "material_ids": EDITABLE_SLOTS},
            "1": {"face_slots": room.slots, "material_ids": BAKED_SLOTS},
            "2": {"face_slots": ramp.slots, "material_ids": (5,)},
        },
        "materials": {
            str(index): {"name": material.name, "path": material.path,
                         "maps": {field: path for field, path, _ in material.maps}}
            for index, material in enumerate(MATERIALS)
        },
        "images": {path: {"width": SIZE, "height": SIZE, "pixels_rgb": pixels}
                   for path, pixels in IMAGES.items()},
        "camera_comparison": {
            "editable_camera_id": 40, "baked_camera_id": 41, "render_size": [640, 360],
            "ceiling_face": 7, "uv_u": "-X", "uv_v": "+Z", "tile_metres": 1,
            "samples": [
                {"screen_xy": [309, 118], "image_xy": [0, 0], "rgb": [240, 30, 22]},
                {"screen_xy": [246, 118], "image_xy": [3, 0], "rgb": [29, 210, 48]},
                {"screen_xy": [307, 78], "image_xy": [0, 3], "rgb": [35, 65, 236]},
                {"screen_xy": [229, 78], "image_xy": [3, 3], "rgb": [242, 211, 25]},
            ],
        },
    }


def fixture_records():
    editable = room_mesh("Editable Room Cache")
    baked = room_mesh("Baked Room Mesh")
    ramp = ramp_mesh()
    records = {
        SCENE: "\n".join(scene_records(editable, baked, ramp)) + "\n",
        MANIFEST: json.dumps(manifest_data(editable, ramp), indent=2) + "\n",
    }
    for material in MATERIALS:
        records[material.path] = "\n".join(("blendity_material 1", *material.records(), ""))
    return records


def prepare(directory):
    # Reserve the destination atomically. An existing directory can contain an artist's edits.
    directory.mkdir()
    for relative_path, contents in fixture_records().items():
        path = directory / relative_path
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(contents.encode("utf-8"))
    for relative_path, pixels in IMAGES.items():
        path = directory / relative_path
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(encode_png(pixels))


def verify(directory):
    for relative_path, contents in fixture_records().items():
        path = directory / relative_path
        if path.read_bytes() != contents.encode("utf-8"):
            raise ValueError(f"{path}: differs from the canonical room fixture")
    for relative_path, pixels in IMAGES.items():
        verify_png(directory / relative_path, pixels)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("command", choices=("prepare", "verify"))
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()
    try:
        action = prepare if args.command == "prepare" else verify
        action(args.directory)
    except (OSError, ValueError) as error:
        print(f"Room fixture {args.command} failed: {error}", file=sys.stderr)
        return 1
    print(f"Room fixture {args.command} complete: {args.directory}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
