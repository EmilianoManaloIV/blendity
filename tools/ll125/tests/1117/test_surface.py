# SPDX-License-Identifier: GPL-2.0-or-later
import math
from pathlib import Path
import sys
from types import SimpleNamespace as NS
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[4] / "bridges/blender/blendity_livelink"))
import surfaces as s


class Evaluate(s._Graph):
    def __init__(self):
        pass

    def math(self, op, x, y, column=5):
        return {"MULTIPLY": x*y, "SUBTRACT": x-y, "LESS_THAN": x < y}[op]


class SurfaceTest(unittest.TestCase):
    def test_alpha(self):
        graph = Evaluate()
        spec = dict(alpha="Mask", opacity=.5, cutoff=.125)
        self.assertEqual(graph.alpha(spec, .5, .5), 1)
        self.assertEqual(graph.alpha(spec, .499, .5), 0)
        self.assertEqual(graph.alpha(dict(alpha="Blend"), .25, .5), .125)
        self.assertEqual(graph.alpha({}, 0, 0), 1)

    def test_constants(self):
        spec = dict(version=1, constants=dict(BaseColor=[128, 64, 255, 127], Metallic=[128, 0, 0, 0]))
        s.validate(spec)
        values = s._constants(spec)
        self.assertAlmostEqual(values["BaseColor"][0], .21586, places=5)
        self.assertEqual(values["BaseColor"][3], 127/255)
        self.assertEqual(values["Metallic"], 128/255)

    def test_reject(self):
        for m in [dict(component=4), dict(uv=True), dict(srgb=True), dict(flip_green=True),
                  dict(radians=math.nan), dict(scale=[1]), dict(offset=[0, math.inf])]:
            with self.assertRaises(ValueError):
                s.validate(dict(version=1, maps=dict(Metallic=m)))

    def test_preflight(self):
        packed = NS(colorspace_settings=NS(name="Non-Color"), channels=4, alpha_mode="CHANNEL_PACKED")
        spec = dict(version=1, maps=dict(Metallic=dict(component=2, uv=1), SeamA={}))
        images = dict(Metallic=packed, SeamA=packed)
        self.assertIn("Contact masks", s._prepare(spec, images, ["UV", "UV2"])[0])
        with self.assertRaises(ValueError):
            s._prepare(spec, images, ["UV"])
        with self.assertRaises(ValueError):
            s._prepare(dict(version=1, procedural=True), {}, [])
        packed.alpha_mode = "STRAIGHT"
        with self.assertRaises(ValueError):
            s._prepare(spec, images, ["UV", "UV2"])

    def test_constant_seam_and_straight_alpha(self):
        self.assertTrue(s._prepare(dict(version=1, constants=dict(SeamB=[128, 0, 0, 0])), {}, []))
        base = NS(colorspace_settings=NS(name="sRGB"), channels=4, alpha_mode="NONE")
        spec = dict(version=1, alpha="Mask", maps=dict(BaseColor={}), procedural=True)
        with self.assertRaises(ValueError):
            s._prepare(spec, dict(BaseColor=base), ["UV"])
        base.alpha_mode = "STRAIGHT"
        self.assertIn("baked", s._prepare(spec, dict(BaseColor=base), ["UV"])[0])

    def test_unlit(self):
        spec = dict(version=1, model="unlit", constants=dict(DetailNormal=[128, 128, 255, 255]))
        self.assertTrue(any("Unlit" in w for w in s._prepare(spec, {}, [])))

    def test_revision(self):
        app = NS(binding=dict(session="a"))
        body = dict(key=7, surface=dict(version=1))
        s.receive(app, dict(body=body, revision="2"), b"")
        with self.assertRaises(ValueError):
            s.receive(app, dict(body=body, revision="1"), b"")
        invalid = dict(key=7, surface=dict(version=1, procedural=True))
        with self.assertRaises(ValueError):
            s.receive(app, dict(body=invalid, revision="3"), b"")
        self.assertEqual(app.surfaces125[7][2], 2)
        app.binding["session"] = "b"
        s.receive(app, dict(body=dict(body, key=8), revision="1"), b"")
        self.assertEqual(list(app.surfaces125), [8])

    def test_stage(self):
        app = NS()
        body = dict(key=7, surface=dict(version=1, maps=dict(Height={})), textures=dict(Height=42))
        s.receive(app, dict(body=body), b"")
        body["surface"]["version"] = 2
        with self.assertRaises(ValueError):
            s.receive(app, body, b"")
        self.assertEqual(app.surfaces125[7][0]["version"], 1)
        s.reset125(app)
        self.assertFalse(app.surfaces125)

    def test_cancel_and_override(self):
        original = object()
        slot = NS(link="OBJECT", material=original)
        obj = NS(mode="OBJECT", material_slots=[slot])
        with self.assertRaises(RuntimeError):
            with s.preview(obj, 0, object()):
                raise RuntimeError("cancel")
        self.assertIs(slot.material, original)
        override = object()
        with s.preview(obj, 0, object()):
            slot.material = override
        self.assertIs(slot.material, override)


if __name__ == "__main__":
    unittest.main()
