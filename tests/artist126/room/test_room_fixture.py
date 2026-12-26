# SPDX-License-Identifier: GPL-2.0-or-later

import json
import math
from pathlib import Path
import re
import shlex
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib


ROOT = Path(__file__).resolve().parents[3]
SCRIPT = ROOT / "tools/artist126/room/a126_room_fixture.py"


def files(directory):
    return {path.relative_to(directory).as_posix(): path.read_bytes()
            for path in directory.rglob("*") if path.is_file()}


def scene_meshes(contents):
    meshes = {}
    mesh = None
    for line in contents.splitlines():
        if line.startswith("mesh "):
            _, mesh_id, name, smooth, vertices, faces = shlex.split(line)
            mesh = {"name": name, "smooth": smooth, "counts": (int(vertices), int(faces))}
            mesh.update({tag: [] for tag in ("v", "f", "t", "g")})
            meshes[int(mesh_id)] = mesh
        elif line == "end":
            mesh = None
        elif mesh and line.split()[0] in mesh:
            tag, *values = line.split()
            mesh[tag].append(tuple(map(float if tag in ("v", "t") else int, values)))
    return meshes


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def subtract(a, b):
    return tuple(x - y for x, y in zip(a, b))


def scene_objects(contents):
    pattern = r'^object (\d+) \d+ "[^"]+" 1\n(.*?)(?=^object |\Z)'
    fields = ("transform ", "Mesh ", "Materials ", "Field_Of_View ", "Physical_Camera ")
    return {int(object_id): dict(line.split(maxsplit=1) for line in body.splitlines() if line.startswith(fields))
            for object_id, body in re.findall(pattern, contents, re.MULTILINE | re.DOTALL)}


def camera_ray(camera, pixel, size, subpixel):
    width, height = size
    x, y = (p + shift for p, shift in zip(pixel, subpixel))
    tan_half_fov = math.tan(math.radians(float(camera["Field_Of_View"])) / 2)
    direction = ((2 * x - width) / height * tan_half_fov, (height - 2 * y) / height * tan_half_fov, 1)
    transform = tuple(map(float, camera["transform"].split()))
    quat_xyz, quat_w = transform[3:6], transform[6]
    twice_cross = tuple(2 * component for component in cross(quat_xyz, direction))
    rotated = tuple(v + quat_w * t + q for v, t, q in zip(direction, twice_cross, cross(quat_xyz, twice_cross)))
    return transform[:3], rotated


def triangle_hit(origin, direction, points):
    a, b, c = points
    u, v = subtract(b, a), subtract(c, a)
    p = cross(direction, v)
    denominator = dot(u, p)
    if abs(denominator) < 1e-9:
        return None
    delta = subtract(origin, a)
    q = cross(delta, u)
    w1, w2 = dot(delta, p) / denominator, dot(direction, q) / denominator
    w0, distance = 1 - w1 - w2, dot(v, q) / denominator
    if min(w0, w1, w2) < 0 or distance <= 0:
        return None
    return distance, (w0, w1, w2), denominator > 0


def mesh_hits(origin, direction, obj, mesh):
    # All three visible fixture meshes are unrotated, unit-scale objects.
    translation = tuple(map(float, obj["transform"].split()[:3]))
    local_origin = subtract(origin, translation)
    first_corner = 0
    for face, (count, *vertices) in enumerate(mesh["f"]):
        for corner in range(1, count - 1):
            corners = (0, corner, corner + 1)
            hit = triangle_hit(local_origin, direction, [mesh["v"][vertices[i]] for i in corners])
            if hit is None:
                continue
            distance, weights, front = hit
            uv = tuple(dot(weights, axis) for axis in zip(*(mesh["t"][first_corner + i] for i in corners)))
            yield distance, face, front, uv
        first_corner += count


class RoomFixtureTest(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory(prefix="room-test-", dir=ROOT)
        self.addCleanup(scratch.cleanup)
        self.scratch = Path(scratch.name)
        self.room = self.scratch / "room with spaces"
        self.cli("prepare")

    def cli(self, command, directory=None, expected=0):
        result = subprocess.run((sys.executable, "-B", str(SCRIPT), command, str(directory or self.room)),
                                cwd=self.scratch, capture_output=True, text=True, check=False)
        self.assertEqual(result.returncode, expected, result.stderr)
        return result

    def test_fresh_copies_match_and_occupied_destination_is_untouched(self):
        second = self.scratch / "second"
        self.cli("prepare", second)
        self.cli("verify", second)
        self.assertEqual(files(self.room), files(second))
        (self.room / "artist edits.txt").write_text("Keep my work", encoding="utf-8")
        before = files(self.room)
        self.cli("prepare", expected=1)
        self.assertEqual(files(self.room), before)
        self.cli("verify")

    def test_scene_records_live_baked_ramp_and_blank_slot(self):
        contents = (self.room / "room.scene").read_text(encoding="utf-8")
        self.assertTrue(contents.startswith('blendity_scene 1\nscene "Artist 1.2.6 Room"\n'))
        self.assertIn('object 10 0 "Editable Room" 1\n', contents)
        self.assertIn('component Blockout 1\n', contents)
        self.assertIn('object 12 10 "Staircase" 1\n', contents)
        self.assertIn('object 20 0 "Baked Room" 1\n', contents)
        self.assertIn('component BlockoutBaked 1\n', contents)
        self.assertRegex(contents, r'Baked_Mesh "[1-9]\d+"\n')
        self.assertIn('Pieces_Id "21"\n', contents)
        self.assertIn('object 21 20 "Blockout Pieces" 0\n', contents)
        self.assertIn('object 22 21 "Baked Room Shell" 1\n', contents)
        self.assertIn('object 23 21 "Baked Staircase" 1\n', contents)
        self.assertIn('object 30 0 "Handmade Ramp" 1\n', contents)
        self.assertIn('Materials 6 0 1 2 3 4 -1\n', contents)
        self.assertIn('Materials 6 0 6 2 3 4 -1\n', contents)
        self.assertIn('active_camera 40\n', contents)
        self.assertIn('object 41 0 "Baked Room Camera" 1\n', contents)

        editable, baked, ramp = scene_meshes(contents).values()
        for mesh in (editable, baked):
            self.assertEqual(mesh["counts"], (32, 22))
            self.assertEqual(len(mesh["v"]), mesh["counts"][0])
            self.assertEqual(len(mesh["f"]), mesh["counts"][1])
            self.assertEqual(len(mesh["t"]), sum(size for size, *_ in mesh["f"]))
            self.assertEqual([slot for slot, in mesh["g"]], [3] * 6 + [0, 2] + [1] * 4 + [4] * 10)
            ceiling = [mesh["v"][index] for index in mesh["f"][7][1:]]
            self.assertEqual({point[1] for point in ceiling}, {3.5})
            self.assertEqual(mesh["t"][28:32], [(-x, z) for x, _, z in ceiling])
        for tag in ("v", "f", "g", "t"):
            self.assertEqual(editable[tag], baked[tag])
        self.assertEqual(ramp["counts"], (6, 5))
        self.assertIn((-0.5, 0.75, 1.0), ramp["v"])
        self.assertIn((0.5, 0.0, -1.0), ramp["v"])

    def test_authored_material_names_match_every_native_reference(self):
        names = ("Floor", "Room Walls", "Office Ceiling", "Room Exterior",
                 "Stair Finish", "Ramp Finish", "Room Walls Copy")
        paths = [f"Assets/room/materials/{name}.mat" for name in names]
        # Use strings for inventory keys so Windows path equality cannot mask a case mismatch.
        material_files = {path for path in files(self.room) if path.lower().endswith(".mat")}
        self.assertEqual(material_files, set(paths))

        manifest = json.loads((self.room / "room.json").read_bytes())
        self.assertEqual(manifest["materials"].keys(), {str(index) for index in range(len(paths))})
        for index, (name, path) in enumerate(zip(names, paths)):
            with self.subTest(material=name):
                record = manifest["materials"][str(index)]
                self.assertEqual(record["name"], name)
                self.assertEqual(record["path"], path)
                contents = (self.room / path).read_text(encoding="utf-8")
                self.assertIn(f'Name "{name}"', contents.splitlines())

        scene = (self.room / "room.scene").read_text(encoding="utf-8")
        material_lines = [shlex.split(line) for line in scene.splitlines() if line.startswith("material ")]
        self.assertEqual(material_lines, [["material", str(index), path] for index, path in enumerate(paths)])
        overrides = ["Floor_Material", "Walls_Material", "Ceiling_Material",
                     "Outside_Material", "Solid_Material"]
        override_lines = [tuple(shlex.split(line)) for line in scene.splitlines() if "_Material " in line]
        editable = paths[:5]
        baked = [paths[0], paths[6], *paths[2:5]]
        self.assertEqual(override_lines, list(zip(overrides, editable)) + list(zip(overrides, baked)))

    def test_distinct_image_bytes_and_shared_wall_paths(self):
        manifest = json.loads((self.room / "room.json").read_bytes())
        self.assertEqual(manifest["version"], 1)
        ceiling = self.room / "Assets/room/ceiling/albedo.png"
        wall = self.room / "Assets/room/wall/albedo.png"
        self.assertNotEqual(ceiling.read_bytes(), wall.read_bytes())
        for name in ("Room Walls", "Room Walls Copy"):
            material = self.room / f"Assets/room/materials/{name}.mat"
            fields = material.read_text(encoding="utf-8")
            self.assertIn('Base_Map "Assets/room/wall/albedo.png" 0\n', fields)
            self.assertIn('Normal_Map "Assets/room/wall/normal.png" 1\n', fields)
            self.assertIn('Roughness_Map "Assets/room/wall/roughness.png" 1\n', fields)

        contents = ceiling.read_bytes()
        self.assertEqual(contents[:8], b"\x89PNG\r\n\x1a\n")
        self.assertEqual(struct.unpack_from(">II", contents, 16), (4, 4))
        length, tag = struct.unpack_from(">I4s", contents, 33)
        self.assertEqual(tag, b"IDAT")
        rows = zlib.decompress(contents[41:41 + length])
        samples = manifest["camera_comparison"]["samples"]
        self.assertEqual([sample["rgb"] for sample in samples],
                         [[240, 30, 22], [29, 210, 48], [35, 65, 236], [242, 211, 25]])
        for sample in samples:
            x, y = sample["image_xy"]
            offset = y * 13 + 1 + x * 3
            self.assertEqual(list(rows[offset:offset + 3]), sample["rgb"])

    def test_missing_corrupt_or_stale_content_fails_verification_without_rewriting(self):
        for relative in ("Assets/room/wall/normal.png", "Assets/room/materials/Room Walls.mat",
                         "room.scene", "room.json"):
            path = self.room / relative
            with self.subTest(path=relative):
                original = path.read_bytes()
                path.unlink()
                self.assertIn(path.name, self.cli("verify", expected=1).stderr)
                self.assertFalse(path.exists())
                wrong = original[:-5]
                path.write_bytes(wrong)
                self.assertIn(path.name, self.cli("verify", expected=1).stderr)
                self.assertEqual(path.read_bytes(), wrong)
                path.write_bytes(original)
        self.cli("verify")

    def test_public_room_matches_a_fresh_preparation(self):
        example = ROOT / "examples/artist126/room"
        self.cli("verify", example)
        public_files, generated_files = files(example), files(self.room)
        self.assertEqual(public_files.keys(), generated_files.keys())
        for relative, contents in generated_files.items():
            with self.subTest(path=relative):
                self.assertEqual(public_files[relative], contents)

    def test_both_cameras_see_the_ceiling_markers_in_screen_order(self):
        contents = (self.room / "room.scene").read_text(encoding="utf-8")
        objects = scene_objects(contents)
        meshes = scene_meshes(contents)
        visible = {object_id: meshes[int(obj["Mesh"])] for object_id, obj in objects.items() if "Mesh" in obj}
        manifest = json.loads((self.room / "room.json").read_bytes())
        comparison = manifest["camera_comparison"]
        render_size = tuple(comparison["render_size"])
        self.assertIn(f"Resolution_X {render_size[0]}\nResolution_Y {render_size[1]}\n", contents)

        pixels = ((309, 118), (246, 118), (307, 78), (229, 78))
        texels = ((0, 0), (3, 0), (0, 3), (3, 3))
        self.assertEqual([tuple(sample["screen_xy"]) for sample in comparison["samples"]], list(pixels))
        self.assertEqual([tuple(sample["image_xy"]) for sample in comparison["samples"]], list(texels))
        cameras = ((comparison["editable_camera_id"], 10), (comparison["baked_camera_id"], 20))
        for object_id in visible:
            rotation_and_scale = tuple(map(float, objects[object_id]["transform"].split()[3:10]))
            self.assertEqual(rotation_and_scale, (0, 0, 0, 1, 1, 1, 1))
        for camera_id, room_id in cameras:
            self.assertEqual(objects[camera_id]["Physical_Camera"], "0")
            slots = objects[room_id]["Materials"].split()[1:]
            ceiling_material = manifest["materials"][slots[2]]
            material_records = (self.room / ceiling_material["path"]).read_text(encoding="utf-8")
            self.assertIn('Base_Map "Assets/room/ceiling/albedo.png" 0\n', material_records)
            self.assertIn("Filter 0\n", material_records)
            for pixel, texel in zip(pixels, texels):
                # Test the whole sample footprint so camera antialiasing cannot cross a texel edge.
                for subpixel in ((0.5, 0.5), (0, 0), (0, 1), (1, 0), (1, 1)):
                    with self.subTest(camera=camera_id, pixel=pixel, subpixel=subpixel):
                        origin, direction = camera_ray(objects[camera_id], pixel, render_size, subpixel)
                        hits = [(distance, object_id, face, front, uv) for object_id, mesh in visible.items()
                                for distance, face, front, uv in mesh_hits(origin, direction, objects[object_id], mesh)]
                        self.assertTrue(hits)
                        _, object_id, face, front, (u, v) = min(hits)
                        self.assertEqual((object_id, face), (room_id, comparison["ceiling_face"]))
                        self.assertTrue(front)
                        self.assertEqual(visible[object_id]["g"][face], (2,))
                        # Material uses closest filtering and repeat. PNG row zero is the top.
                        self.assertEqual((math.floor(4 * u) % 4, math.floor(4 * (1 - v)) % 4), texel)

    def test_wall_albedo_cannot_pass_as_the_ceiling_albedo(self):
        ceiling = self.room / "Assets/room/ceiling/albedo.png"
        wall = self.room / "Assets/room/wall/albedo.png"
        original = ceiling.read_bytes()
        ceiling.write_bytes(wall.read_bytes())
        self.assertIn("unexpected PNG pixels", self.cli("verify", expected=1).stderr)
        self.assertEqual(ceiling.read_bytes(), wall.read_bytes())
        ceiling.write_bytes(original)
        self.cli("verify")


if __name__ == "__main__":
    unittest.main()
