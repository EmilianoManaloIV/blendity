# SPDX-License-Identifier: GPL-2.0-or-later
"""py -B tools/ll125/tests/1118/test_photometry.py"""
import json
import math
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace as NS

sys.path.insert(0, str(Path(__file__).resolve().parents[4] / "bridges/blender/blendity_livelink"))
import photometry as p

FRAME = dict(position=[1, 2, 3], forward=[0, 0, 1], up=[0, 1, 0])
ROW = dict(**FRAME, ordinal=0, kind=2, unit=0, assumed_unit=2, intensity=100, color=[1, 1, 1],
           kelvin=0, range_m=10, inner_deg=20, outer_deg=40, width_m=4, height_m=2, mode=0,
           shadows=2, shadow_strength=1, shadow_radius_m=0.2, shadow_angle_deg=1)
HDRI = dict(type="environment", mode=2, rotation_deg=90, strength=2, hdri_asset="42")
PROBE = dict(**FRAME, type="probe", kind=0, owner="7", revision="8", center=[3, 4, 5],
             size_m=[2, 4, 6], capture=None)


def message(body, revision=1):
    return dict(t="ll125_lights", feature="lights", peer="blender-a", session="s1", scene="room", v=1,
                version=1, owner="0" if body["type"] == "environment" else "7", revision=str(revision), body=body)


class Block(dict):
    users = 1
    library = animation_data = None


class TestLight(unittest.TestCase):
    def setUp(self):
        self.obj = Block()
        self.obj.type = "LIGHT"
        self.obj.data = Block()
        self.obj.data.type = "POINT"
        self.obj.data.energy = 10
        self.obj.data.color = (1, 1, 1)
        self.obj.data.use_nodes = True
        self.obj.constraints = []
        self.obj.parent = None
        self.obj.matrix_world = NS(to_scale=lambda: (1, 1, 1))
        self.obj.matrix_basis = NS(to_scale=lambda: (2, -4, 1))
        p.mark_light(self.obj)
        self.link = NS(scene=NS(render=NS(engine="CYCLES")), _get=lambda oid: self.obj if oid == 7 else None)

    def send(self, body, rev=1):
        p.LL125_HANDLERS["lights"][1](self.link, message(body, rev), b"")
        return self.link.status125

    def tearDown(self):
        p.reset125(self.link)

    def test_legacy_replay(self):
        def legacy(obj, msg):
            obj.data.energy = 888
        self.obj.data.clear()
        self.assertFalse(p.legacy_light(self.obj, {}, legacy))
        self.assertEqual(self.obj.data.energy, 10)
        p.mark_light(self.obj)
        self.assertTrue(p.legacy_light(self.obj, {}, legacy))
        body = dict(type="lights", lights=[ROW])
        self.send(body)
        self.assertFalse(p.legacy_light(self.obj, {}, legacy))
        self.assertIn("stale", self.send(body))
        self.assertAlmostEqual(self.obj.data.energy, 400*math.pi/683)
        p.reset125(self.link)
        self.assertTrue(p.legacy_light(self.obj, {}, legacy))
        self.assertEqual(self.obj.data.energy, 888)

    def test_spot(self):
        for engine in ("BLENDER_EEVEE", "CYCLES"):
            plan = p.light_plan(ROW, engine)
            self.assertAlmostEqual(plan["energy"]*683/(4*math.pi*2**2), 25)
            self.assertEqual(plan["position"], (-1, -3, 2))
            self.assertEqual(plan["forward"], (0, -1, 0))
            self.assertEqual(plan["up"], (0, 0, 1))
            self.assertEqual(plan["spot_size"], math.radians(40))
            self.assertEqual(plan["use_custom_distance"], engine != "CYCLES")
            self.assertIn("assumed candela", plan["status"])

    def test_units(self):
        for kind, unit, factor in ((0, 1, 1), (1, 2, 4*math.pi), (1, 3, 1), (3, 3, 1),
                                   (3, 4, 8*math.pi), (4, 4, 2*math.pi**2)):
            plan = p.light_plan(dict(ROW, kind=kind, unit=unit, assumed_unit=0), "CYCLES")
            self.assertAlmostEqual(plan["energy"], 100*factor/683)
            if kind == 0:
                self.assertAlmostEqual(plan["angle"], math.radians(1))

    def test_shadows_and_temperature(self):
        plan = p.light_plan(dict(ROW, kelvin=3000, shadow_strength=0), "CYCLES")
        self.assertFalse(plan["use_shadow"])
        self.assertAlmostEqual(plan["color"][1], 0.4786, places=3)
        self.assertEqual(p.light_plan(dict(ROW, shadows=1), "CYCLES")["shadow_soft_size"], 0)

    def test_invalid(self):
        for change in (dict(intensity=float("inf")), dict(kind=True), dict(unit=2), dict(assumed_unit=4),
                       dict(up=[0, 0, -1]), dict(inner_deg=50), dict(color=[1, 1, -1]), dict(width_m=0)):
            self.assertIn("skipped", self.send(dict(type="lights", lights=[dict(ROW, **change)])))
            self.assertEqual(self.obj.data.energy, 10)

    def test_area_and_replay(self):
        body = dict(type="lights", lights=[dict(ROW, kind=4, assumed_unit=4)])
        self.assertIn("assumed nit", self.send(body))
        data = self.obj.data
        self.assertEqual((data.shape, data.size, data.size_y), ("ELLIPSE", 2, 0.5))
        self.assertIn("stale", self.send(dict(type="lights", lights=[])))
        self.assertGreater(data.energy, 0)
        self.send(dict(type="lights", lights=[]), 2)
        self.assertEqual(data.energy, 0)
        self.assertIn("previous light state retained", self.send(dict(type="lights", lights=[ROW, ROW]), 3))
        self.assertEqual(data.energy, 0)
        p.reset125(self.link)
        self.send(body)
        self.assertGreater(data.energy, 0)
        data.energy = 123
        self.assertIn("preserved", self.send(body, 2))
        self.assertFalse(p.legacy_light(self.obj, {}, lambda *_: self.fail("overwrote local light")))
        self.assertEqual(data.energy, 123)

    def test_node_edits(self):
        socket = NS(default_value=1.0)
        node = NS(name="Emission", type="EMISSION", mute=False, inputs=[socket])
        self.obj.data.node_tree = NS(nodes=[node], links=[], animation_data=None)
        p.mark_light(self.obj)
        socket.default_value = 0.5
        self.assertIn("preserved", self.send(dict(type="lights", lights=[])))
        self.assertEqual(self.obj.data.energy, 10)

    def test_world(self):
        rotation = NS(default_value=(0, 0, 0), is_linked=False)
        strength = NS(default_value=1, is_linked=False)
        world = self.link.scene.world = Block()
        world.node_tree = NS(animation_data=None, nodes={
            "BL Environment": NS(image=NS(name="test")),
            "BL Mapping": NS(inputs={"Rotation": rotation}),
            "BL Background": NS(inputs={"Strength": strength})})
        self.assertFalse(p.receive(self.link, message(dict(HDRI, hdri_asset="0")), b""))
        self.assertIn("unresolved asset", self.link.status125)
        self.assertIn("metadata", self.send(HDRI))
        p.mark_world(world, 42)
        self.assertIn("skipped", self.send(dict(HDRI, hdri_asset="43")))
        self.send(HDRI)
        self.assertAlmostEqual(rotation.default_value[2], -math.pi/2)
        self.assertEqual(strength.default_value, 2)
        strength.default_value = 4
        self.assertIn("preserve", self.send(HDRI, 2))
        self.assertEqual(strength.default_value, 4)

    def test_retire(self):
        self.send(PROBE)
        self.send(dict(PROBE, kind=1), 2)
        retire = dict(type="probe", owner="7", kind=1, revision="3", retire=True)
        self.assertIn("stale", self.send(retire, 1))
        self.assertIn("invalid", self.send(dict(retire, revision="2"), 3))
        self.assertIn("blendity_probe_reflection", self.obj)
        self.assertIn("Retired", self.send(retire, 3))
        self.assertNotIn("blendity_probe_reflection", self.obj)
        self.assertIn("blendity_probe_irradiance", self.obj)

    def test_probe(self):
        self.assertIn("path tracing", self.send(PROBE))
        self.assertEqual(json.loads(self.obj["blendity_probe_irradiance"])["size"], [2, 6, 4])
        self.link.scene.render.engine = "BLENDER_EEVEE"
        capture = dict(format="cube_rgb", source="blendity", revision="7", data=[1]*18)
        body = dict(PROBE, kind=1, capture=capture)
        self.assertIn("stale", self.send(body, 2))
        capture["revision"] = "8"
        self.assertIn("recapture", self.send(body, 2))
        stored = self.obj["blendity_probe_reflection"]
        self.assertIn("metadata only", stored)
        self.assertNotIn("data\":", stored)


if __name__ == "__main__":
    unittest.main()
