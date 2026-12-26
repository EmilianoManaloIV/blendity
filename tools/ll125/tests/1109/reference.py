# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU reference vectors and source checks. Godot runs test.gd separately."""
import math
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[4]
SOURCE = (ROOT / "bridges/godot/addons/blendity_livelink/materials.gd").read_text()


class Surface(unittest.TestCase):
    def test_uv_basis(self):
        self.assertIn("Transform2D(-float", SOURCE)
        self.assertIn("Vector2(offset[0], 1.0 - offset[1]) - t.y", SOURCE)
        for angle in (0, math.pi / 2, -0.38):
            c, s = math.cos(angle), math.sin(angle)
            for sx in (-2, 0, 2):
                for sy in (-3, 0, 3):
                    for u, v in ((0, 0), (1, 1), (0.25, 0.75)):
                        x, y = u * sx, (1 - v) * sy
                        expected = (x*c - y*s + 0.1, 1 - (x*s + y*c + 0.25))
                        actual = (u*c*sx + v*s*sy + 0.1 - s*sy,
                                  -u*s*sx + v*c*sy + 0.75 - c*sy)
                        for a, b in zip(actual, expected):
                            self.assertAlmostEqual(a, b)

    def test_linear_channels(self):
        self.assertIn('if key in COLORS else ""', SOURCE)
        self.assertIn('values.get("detail_mask", "0.0")', SOURCE)
        self.assertIn("mix(ALBEDO, adjacent, 0.5 * %s)", SOURCE)
        self.assertIn("ALPHA = coverage * base.a * %s", SOURCE)
        self.assertNotIn("p_detail_color.a", SOURCE)
        self.assertAlmostEqual(((128 / 255 + .055) / 1.055)**2.4, .21586, places=5)
        self.assertAlmostEqual(.5 * 128 / 255, .25098, places=5)
        self.assertLess(127 / 255, .5)

    def test_assignment(self):
        apply = SOURCE.split("func _apply(")[1].split("static func _assign(")[0]
        self.assertEqual(apply.count("_assign(applier,"), 1)
        for check in ("Stale material revision", "Preserved local material override",
                      "_preflight(applier,", "if not result.ok"):
            self.assertLess(apply.index(check), apply.index("_assign(applier,"))
        self.assertNotIn("mesh.surface_set_material", SOURCE)


if __name__ == "__main__":
    unittest.main()
