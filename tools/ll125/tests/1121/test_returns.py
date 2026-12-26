# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU checks for the Blender return adapter, with isolated API doubles."""
import copy
import importlib.util
import json
import math
from pathlib import Path
import sys
from types import SimpleNamespace as NS
import unittest
from unittest.mock import patch

path = Path(__file__).resolve().parents[4] / "bridges/blender/blendity_livelink/snapshot.py"
spec = importlib.util.spec_from_file_location("bridge.snapshot", path)
adapter = importlib.util.module_from_spec(spec)
context = NS(mode="OBJECT")
with patch.dict(sys.modules, {"bridge": NS(discovery=None), "bpy": NS(context=context)}):
    spec.loader.exec_module(adapter)


class Returns(unittest.TestCase):
    def setUp(self):
        self.data = NS(session_uid=42, users=1, library=None, animation_data=None, shape_keys=None,
                       vertices=[NS(co=[x, 0, 0]) for x in range(3)], polygons=[NS(vertices=[0, 1, 2])],
                       edges=[], loops=range(3))
        self.obj = NS(get=lambda k, default=None: 3, session_uid=2, name="Door", type="MESH", mode="OBJECT", library=None,
                      parent=None, animation_data=None, modifiers=[], constraints=[], data=self.data,
                      location=[0, 0, 0], scale=[1, 2, 3], rotation_mode="QUATERNION",
                      rotation_quaternion=NS(x=0, y=0, z=0, w=1))
        context.mode = "OBJECT"
        context.scene = NS(objects={"Door": self.obj})
        self.binding = dict(peer="blender-a", scene="house", session="s1")
        self.a = NS(counts={}, collection=context.scene, scene=context.scene, playing=False, binding=self.binding, _get={3: self.obj}.get)

    def send(self, op, **fields):
        msg = dict(self.binding, op=op, t="edits", v=1)
        msg.update(fields)
        return adapter.receive(self.a, msg)

    def bind(self, field):
        self.send("bind", field=field, target="v1/house/room/i1/wall", id=3, base="7", sequence="9")
        self.assertIsNotNone(self.a.return_edit)
        self.assertIsNone(self.send("poll"))

    def value(self):
        return json.loads(self.send("poll")["changes"][0]["value"])

    def test_wire_transform_explicit_only(self):
        queue = []
        session = NS(binding=self.binding, queue=queue.append)
        wire = dict(self.binding, v=1, version=1, project="house", origin="blender-a",
                    feature="edits", sequence="9")
        base = dict(wire, t="ll125_edit_base", field="transform", target="v1/house/object/3/root",
                    id="3", base="7", value="[0,0,0,0,0,0,1,1,3,2]")
        adapter.receive(self.a, base)
        self.obj.location[0] = 3
        self.assertFalse(queue)
        adapter.propose_transform(self.a, session, self.obj)
        self.assertEqual(queue[0]["changes"][0]["base"], "7")
        with self.assertRaises(ValueError):
            adapter.propose_transform(self.a, session, self.obj)
        ack = dict(wire, t="ll125_ack", kind="ack", status="applied", revision="8")
        with self.assertRaises(ValueError):
            adapter.receive(self.a, dict(ack, revision="7"))
        self.assertTrue(self.a.pending_transform)
        adapter.receive(self.a, ack)
        self.assertIsNone(self.a.pending_transform)
        self.assertEqual(self.a.transform_bases, {})

    def test_commit_ack_undo(self):
        self.bind("transform")
        context.mode = "EDIT_MESH"
        self.obj.location = [1, 2, 3]
        self.assertIsNone(self.send("poll"))
        context.mode = "OBJECT"
        self.assertIsNone(self.send("poll", session="other"))
        self.assertEqual(self.value(), [1, 3, -2, 0, 0, 0, 1, 1, 3, 2])
        self.obj.location = [0, 0, 0]
        ack = dict(kind="ack", version=1, origin="blender-a", project="house",
                   sequence="9", revision="8", status="applied")
        self.send("ack", ack=dict(ack, sequence="8"))
        self.assertIsNone(self.send("poll"))
        context.mode = "EDIT_MESH"
        self.send("ack", ack=ack)
        context.mode = "OBJECT"
        undo = self.send("poll")
        self.assertEqual(undo["sequence"], "10")
        self.assertEqual(undo["changes"][0]["base"], "8")
        self.send("ack", ack=dict(ack, sequence="10", status="conflict"))
        self.assertIsNone(self.a.return_edit)

    def test_duplicate_rename_reset(self):
        self.bind("mesh")
        duplicate = copy.deepcopy(self.obj)
        duplicate.session_uid = 4
        duplicate.data.vertices[0].co[1] = 5
        context.scene.objects["Copy"] = duplicate
        self.assertIsNone(self.send("poll"))
        self.obj.name = self.data.name = "New"
        context.scene.objects = {"New": self.obj}
        self.data.vertices[0].co[1] = 3
        self.assertEqual(self.value()["positions"][0], [0, 0, -3])
        adapter.reset125(self.a)
        self.assertIsNone(self.send("poll"))
        self.bind("mesh")
        self.data.polygons[0].vertices.reverse()
        self.assertIsNone(self.send("poll"))
        self.assertIn("topology", self.a.status125)

    def test_duplicate_reopen_and_import(self):
        self.bind("transform")
        self.a.counts["transform"] = 1
        self.obj.location[0] = 3
        self.assertIsNone(self.send("poll"))
        self.assertIsNone(self.a.return_edit)
        context.scene.objects["Copy"] = copy.deepcopy(self.obj)
        self.send("bind", field="transform", target="v1/house/room/i1/wall", id=3, base="7", sequence="9")
        self.assertIn("Ambiguous", self.a.status125)

    def test_light(self):
        self.obj.type = "LIGHT"
        self.a.lights = {3: dict(type="point", range=2)}
        self.data.type, self.data.energy, self.data.color = "POINT", 0, [1, 1, 1]
        self.bind("light")
        self.data.energy = math.pi**2
        self.assertAlmostEqual(self.value()["intensity"], 1)

    def test_area_transform_does_not_change_light(self):
        self.obj.type = "LIGHT"
        self.a.lights = {3: dict(type="area")}
        self.obj.scale = NS(x=1, y=1)
        vars(self.data).update(type="AREA", energy=3, color=[1, 1, 1], size=2, shape="SQUARE")
        self.bind("light")
        self.obj.scale.x = 2
        self.assertIsNone(self.send("poll"))
        self.assertIsNone(self.a.return_edit)

    def test_camera(self):
        self.obj.type = "CAMERA"
        vars(self.data).update(type="PERSP", clip_start=.1, clip_end=100, lens=50, ortho_scale=2,
                               sensor_width=36, sensor_height=24, sensor_fit="AUTO", shift_x=0, shift_y=0, angle_y=.5)
        self.bind("camera")
        self.data.lens = 80
        self.assertEqual(self.value()["focal_length"], 80)
        adapter.reset125(self.a)
        self.data.sensor_fit = "VERTICAL"
        self.bind("camera")
        self.data.angle_y = math.pi / 4
        self.assertEqual(self.value(), {"near": .1, "far": 100, "fov": 45})

    def test_material(self):
        class Inputs(dict):
            def __iter__(self):
                return iter(self.values())
        sockets = Inputs({k: NS(default_value=v, is_linked=False) for k, v in
                          zip(("Base Color", "Roughness", "Metallic", "Alpha"), ([1]*4, .5, .2, .3))})
        tree = NS(animation_data=None, nodes=[NS(type="BSDF_PRINCIPLED", inputs=sockets, outputs={"BSDF": NS(is_linked=True)}), NS(type="OUTPUT")])
        self.obj.material_slots = [NS(link="DATA")]
        class Material(NS):
            def __contains__(self, key):
                return key == "blendity_key"

            def __getitem__(self, key):
                return 123
        self.data.materials = [Material(users=1, library=None, animation_data=None, node_tree=tree, session_uid=7)]
        self.a.slots = {3: [123]}
        self.a._material = {123: self.data.materials[0]}.get
        self.bind("material")
        sockets["Metallic"].default_value = .8
        value = self.value()
        self.assertEqual(value["metallicFactor"], .8)
        self.assertEqual(value["baseColorFactor"][3], .3)
        adapter.reset125(self.a)
        self.data.materials[0] = copy.deepcopy(self.data.materials[0])
        self.data.materials[0].session_uid = 8
        self.send("bind", field="material", target="v1/house/room/i1/wall", id=3, base="7", sequence="10")
        self.assertIn("imported slot", self.a.status125)


if __name__ == "__main__":
    unittest.main()
