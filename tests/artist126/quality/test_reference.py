# SPDX-License-Identifier: GPL-2.0-or-later
import json
import os
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib
from pathlib import Path


ROOT = Path(__file__).resolve().parents[3]
TOOL = ROOT / "tools/artist126/quality/a126_quality_reference.py"
EXPECTED_JSON = """{
  "v": 1,
  "baseline": "727fe12adfed8370659e21271e9b94654251219c",
  "meshes": [{
    "id": "ceiling-seam",
    "positions": [[0, 2, 0], [3, 2, 0], [0, 2, 2], [4, 2, 3]],
    "triangles": [[0, 1, 2], [2, 1, 3]],
    "face_slots": [1, 0],
    "uv0": [[0, 0], [0.75, 0], [0, 0.5], [0.125, 0.75], [0.625, 0.25], [1, 1]],
    "uv1": [[0.125, 0.125], [0.375, 0.125], [0.125, 0.375],
            [0.625, 0.625], [0.875, 0.625], [0.875, 0.875]]
  }],
  "textures": [{
    "path": "ceiling/pattern.png", "width": 3, "height": 2,
    "rgba": [[240, 20, 60, 255], [30, 210, 80, 255], [80, 60, 220, 64],
             [210, 170, 30, 0], [40, 130, 180, 128], [190, 40, 150, 255]]
  }, {
    "path": "wall/pattern.png", "width": 3, "height": 2,
    "rgba": [[25, 180, 105, 255], [150, 50, 10, 64], [30, 75, 190, 255],
             [220, 120, 45, 255], [135, 25, 175, 0], [50, 205, 215, 128]]
  }],
  "probes": [
    {"id": "reflection-a", "kind": "reflection", "position": [0.5, 1.25, 1.75]},
    {"id": "light-a", "kind": "light", "position": [2.75, 0.75, 0.25]}
  ]
}"""


class ReferenceTest(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory(dir=ROOT)
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        self.fixture = self.root / "room quality"
        generated = self.run_tool("generate", self.fixture)
        self.assertEqual(generated.returncode, 0, generated.stderr)
        self.snapshot = self.fixture / "reference.json"

    def run_tool(self, *args):
        return subprocess.run([sys.executable, "-B", str(TOOL), *map(str, args)],
                              cwd=self.root, capture_output=True, text=True, check=False)

    def assert_rejected(self, field):
        report = self.run_tool("check", self.snapshot)
        self.assertEqual(report.returncode, 1, report.stdout)
        self.assertIn(field, report.stderr)

    def test_fixture_contains_pinned_mesh_uvs_slots_probe_positions_and_pixels(self):
        expected = json.loads(EXPECTED_JSON)
        self.assertEqual(json.loads(self.snapshot.read_text(encoding="utf-8")), expected)
        for texture in expected["textures"]:
            with self.subTest(path=texture["path"]):
                data = (self.fixture / texture["path"]).read_bytes()
                self.assertEqual(data[:8], b"\x89PNG\r\n\x1a\n")
                offset = 8
                chunks = []
                while offset < len(data):
                    size, kind = struct.unpack_from(">I4s", data, offset)
                    body = data[offset + 8:offset + 8 + size]
                    crc, = struct.unpack_from(">I", data, offset + 8 + size)
                    self.assertEqual(crc, zlib.crc32(kind + body))
                    chunks.append((kind, body))
                    offset += size + 12
                self.assertEqual([kind for kind, _ in chunks], [b"IHDR", b"IDAT", b"IEND"])
                self.assertEqual(struct.unpack(">IIBBBBB", chunks[0][1]), (3, 2, 8, 6, 0, 0, 0))
                source_pixels = texture["rgba"]
                expected_rows = (
                    b"\0" + bytes(sum(source_pixels[:3], [])) + b"\0" + bytes(sum(source_pixels[3:], []))
                )
                self.assertEqual(zlib.decompress(chunks[1][1]), expected_rows)

    def test_regeneration_is_stable_and_preserves_existing_files(self):
        other = self.root / "other"
        report = self.run_tool("generate", other)
        self.assertEqual(report.returncode, 0, report.stderr)
        paths = ["reference.json", "ceiling/pattern.png", "wall/pattern.png"]
        originals = {name: (self.fixture / name).read_bytes() for name in paths}
        for name in paths:
            self.assertEqual((other / name).read_bytes(), originals[name])
        unrelated = self.fixture / "existing.txt"
        unrelated.write_bytes(b"untouched")
        refused = self.run_tool("generate", self.fixture)
        self.assertEqual(refused.returncode, 1, refused.stdout)
        self.assertEqual(unrelated.read_bytes(), b"untouched")
        for name in paths:
            self.assertEqual((self.fixture / name).read_bytes(), originals[name])
        report = self.run_tool("check", self.snapshot)
        self.assertEqual(report.returncode, 0, report.stderr)

    def test_fixture_paths_work_with_a_legacy_console_encoding(self):
        directory = self.root / "\u8a66\u9a13 fixture"
        environment = dict(os.environ, PYTHONIOENCODING="cp1252")
        for command, path in (("generate", directory), ("check", directory / "reference.json")):
            with self.subTest(command=command):
                result = subprocess.run(
                    [sys.executable, "-B", str(TOOL), command, str(path)],
                    cwd=self.root, env=environment, capture_output=True, check=False,
                )
                self.assertEqual(result.returncode, 0, result.stderr)

    def test_reordered_object_keys_are_accepted(self):
        self.snapshot.write_text(json.dumps(json.loads(EXPECTED_JSON), sort_keys=True), encoding="utf-8")
        report = self.run_tool("check", self.snapshot)
        self.assertEqual(report.returncode, 0, report.stderr)

    def test_stale_and_malformed_snapshots_fail(self):
        for field, old, new in (
            ("snapshot.v", '"v": 1', '"v": 2'),
            ("snapshot.baseline", "727fe12adfed8370659e21271e9b94654251219c", "stale"),
            ("snapshot.v", '"v": 1', '"v": true'),
            ("duplicate JSON key", '"id": "light-a"', '"id": "light-a", "id": "light-a"'),
            ("nonfinite JSON value", "2.75", "NaN"),
            ("nonfinite JSON value", "2.75", "-Infinity"),
            ("position[0]", "2.75", "1e999"),
            ("expected int", '"height": 2', '"height": 2.0'),
            ("snapshot.textures[0].path", "ceiling/pattern.png", "../pattern.png"),
        ):
            with self.subTest(field=field, mutation=new):
                self.snapshot.write_text(EXPECTED_JSON.replace(old, new, 1), encoding="utf-8")
                self.assert_rejected(field)

    def test_fixture_checks_values_even_when_channel_shapes_match(self):
        for location, changed in (
            (("meshes", 0, "positions", 3, 0), 5),
            (("meshes", 0, "triangles", 0), [0, 2, 1]),
            (("meshes", 0, "face_slots"), [0, 1]),
            (("meshes", 0, "uv0", 3, 0), 0.25),
            (("meshes", 0, "uv1", 3, 0), 0.75),
            (("textures", 1, "rgba", 4, 3), 1),
            (("probes", 0, "kind"), "light"),
            (("probes", 1, "position", 0), 2.5),
        ):
            with self.subTest(location=location):
                damaged = json.loads(EXPECTED_JSON)
                parent = damaged
                field = "snapshot"
                for key in location[:-1]:
                    parent = parent[key]
                    field += f"[{key}]" if isinstance(key, int) else f".{key}"
                last = location[-1]
                parent[last] = changed
                field += f"[{last}]" if isinstance(last, int) else f".{last}"
                self.snapshot.write_text(json.dumps(damaged), encoding="utf-8")
                self.assert_rejected(field)

    def test_same_basename_texture_swap_or_missing_png_fails(self):
        wall = self.fixture / "wall/pattern.png"
        ceiling = self.fixture / "ceiling/pattern.png"
        wall.write_bytes(ceiling.read_bytes())
        self.assert_rejected("wall/pattern.png")
        wall.unlink()
        report = self.run_tool("check", self.snapshot)
        self.assertEqual(report.returncode, 1, report.stdout)
        self.assertIn("pattern.png", report.stderr)

    def test_corruption_controls_run_from_a_disposable_directory(self):
        report = self.run_tool("selftest")
        self.assertEqual(report.returncode, 0, report.stderr)
        self.assertIn("selftest passed", report.stdout)


if __name__ == "__main__":
    unittest.main()
