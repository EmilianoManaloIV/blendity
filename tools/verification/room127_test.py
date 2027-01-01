# SPDX-License-Identifier: GPL-2.0-or-later
"""Run directly with py -B tools/verification/room127_test.py."""

import json
from pathlib import Path
import re
import tempfile
import unittest
import zlib

import room127


class SharedRoom(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory(dir=Path(__file__).parent)
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name) / "Room 127"
        room127.prepare(self.root)
        self.data = json.loads((self.root / "room.json").read_text())
        self.scene = (self.root / self.data["scene"]).read_text()

    def test_six_walls_share_geometry_and_keep_distinct_transforms(self):
        records = self.scene.split("\nobject ")[1:]
        objects = self.data["objects"]
        self.assertEqual(len(records), 10)
        self.assertEqual([o["id"] for o in objects], [*range(10, 16), 20, 21, 22, 23])
        for obj, record in zip(objects, records):
            header, transform, components = record.split("\n", 2)
            self.assertEqual(header, f'{obj["id"]} 0 "{obj["name"]}" 1')
            values = list(map(float, transform.split()[1:]))
            self.assertEqual(values[:3], obj["position"])
            self.assertEqual(values[7:10], obj["scale"])
            for actual, wanted in zip(values[3:7], obj["rotation"]):
                self.assertAlmostEqual(actual, wanted)
            self.assertIn(f'\nMesh {obj["mesh"]}\n', components)
            self.assertIn(f'\nMaterials 1 {obj["material"]}\n', components)
        self.assertEqual(len({tuple(o["position"]) for o in objects[:6]}), 6)
        self.assertEqual([(o["mesh"], o["material"]) for o in objects[:6]], [(0, 0)] * 6)
        self.assertEqual(self.scene.count("component Collider 1\nShape 0\nSize 3 3 0.2\n"), 6)
        self.assertEqual(objects[6]["scale"], [-1, 1, 1])
        self.assertEqual(objects[6]["material"], 1)

    def test_door_clearance_stair_rises_and_counts(self):
        self.assertEqual(self.data["counts"], dict(objects=10, meshes=4, materials=3, walls=6,
                                                  alpha_maps=2, hdri=1, doorways=1, steps=3, nested_prefabs=1))
        meshes = self.scene.split("\nmesh ")[1:]
        self.assertEqual(len(meshes), 4)
        for i, text in enumerate(meshes):
            mesh = self.data["meshes"][i]
            self.assertEqual(text.count("\nv "), mesh["vertices"])
            self.assertEqual(text.count("\nf "), mesh["faces"])
            self.assertEqual(len(re.findall("^g 0$", text, re.M)), mesh["faces"])

        def vertices(index):
            return [tuple(map(float, row.split())) for row in re.findall("^v (.*)$", meshes[index], re.M)]

        door = vertices(2)
        self.assertEqual(max(x for x, y, z in door[:8]), -0.75)
        self.assertEqual(min(x for x, y, z in door[8:16]), 0.75)
        self.assertEqual(min(y for x, y, z in door[16:]), 2.25)
        self.assertEqual(sorted({y for x, y, z in vertices(3)}), [0, 0.2, 0.4, 0.6])

    def test_bound_alpha_and_linear_highlight(self):
        for i, mat in enumerate(self.data["materials"]):
            body = (self.root / mat["path"]).read_text().split("\n", 1)[1]
            self.assertIn(f'material {i} "{mat["path"]}"\n{body}end', self.scene)
            if i == 2:
                continue
            self.assertIn(f'Surface_Type {i + 1}', body)
            self.assertIn(f'Base_Map "{mat["texture"]}" 0', body)
            png = (self.root / mat["texture"]).read_bytes()
            self.assertEqual(png[24:26], bytes([8, 6]))
            rows = zlib.decompress(png[png.index(b"IDAT") + 4:])
            self.assertEqual(len(rows), 68)
            self.assertEqual(set(rows[4:17:4]), {0, 255} if i == 0 else {64, 128, 192, 255})
        path = self.data["world"]["hdri"]
        self.assertIn(f'world\nSource 2\nHDRI "{path}" 1\nStrength 1', self.scene)
        pixels = (self.root / path).read_bytes().split(b"-Y 2 +X 4\n")[1]
        self.assertEqual(len(pixels), 32)
        self.assertEqual(pixels[0] * 2 ** (pixels[3] - 136), 8)

    def test_engine_only_nested_prefab(self):
        prefab = self.data["prefab"]
        entry = (self.root / prefab["root"]).read_text()
        self.assertIn('path="res://Bell.tscn" id="1_bell"', entry)
        self.assertIn('name="Bell" parent="." instance=ExtResource("1_bell")', entry)
        self.assertIn("Vector3(0, 2.6, -3.25)", entry)
        self.assertIn('name="Bell" type="MeshInstance3D"', (self.root / prefab["child"]).read_text())
        self.assertNotIn("Bell", self.scene)
        self.assertTrue((self.root / prefab["unity"]).is_file())

    def test_replay_and_refusal_preserve_edits(self):
        second = self.root.parent / "second"
        self.assertEqual(room127.prepare(second), self.data)
        for path in self.root.rglob("*"):
            if path.is_file():
                self.assertEqual(path.read_bytes(), (second / path.relative_to(self.root)).read_bytes())
        scene = self.root / "room.scene"
        scene.write_text("edited")
        with self.assertRaises(FileExistsError):
            room127.prepare(self.root)
        with self.assertRaisesRegex(ValueError, "room.scene"):
            room127.verify(self.root)
        self.assertEqual(scene.read_text(), "edited")
        (second / self.data["world"]["hdri"]).unlink()
        with self.assertRaises(FileNotFoundError):
            room127.verify(second)


if __name__ == "__main__":
    unittest.main()
