"""Small saved-inventory controls, including Blender object inspection without an editor."""
import copy
import importlib.util
from pathlib import Path
import sys
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import native_check

ROOT = Path(__file__).resolve().parent
ROW = dict(id="41", lods=[48, 24], geometry="Hall:16", lighting="live", materials=["Local"])
SAVED = dict(meshes=[ROW], lights=["Key:1"], groups=["7"])
PLAN = dict(target="unity", bindings=["7"], actions=["7"], native=SAVED,
            owners={"41": "v1/house/room/i1/wall"}, fixture_sha256="a" * 64)
VISIT = dict(SAVED, nonce="new", target="unity", group="7", floor=True,
             events=["outside", "unbound", "reset", "enter", "visible", "exit", "restored"])


class Native(unittest.TestCase):
    def test_visits(self):
        for target in ("unity", "godot", "unreal"):
            plan = dict(PLAN, target=target)
            native_check.validate_native(plan)
            native_check.compare(plan, dict(VISIT, target=target), "new")
        for patch_data in (dict(connected=True), dict(startup_actions=["7"]),
                           dict(floor=False), dict(group="5"), dict(events=VISIT["events"][1:]),
                           dict(nonce="old"), dict(target="godot"), dict(groups=[]), dict(lights=[])):
            with self.assertRaises(ValueError):
                native_check.compare(PLAN, dict(VISIT, **patch_data), "new")

    def test_mesh(self):
        for field, value in (("materials", ["Source"]), ("lods", [48]), ("lighting", "lost"),
                             ("geometry", "Other:16"), ("id", "42")):
            result = copy.deepcopy(VISIT)
            result["meshes"][0][field] = value
            with self.assertRaises(ValueError):
                native_check.compare(PLAN, result, "new")
        with self.assertRaises(ValueError):
            native_check.validate_native(dict(PLAN, owners={}))
        with self.assertRaises(ValueError):
            native_check.validate_native(dict(PLAN, native=dict(SAVED, meshes=[ROW, ROW])))

    def test_reopen(self):
        spec = importlib.util.spec_from_file_location("reopen", ROOT / "native/reopen.py")
        module = importlib.util.module_from_spec(spec)
        with patch.dict(sys.modules, bpy=SimpleNamespace()):
            spec.loader.exec_module(module)

        class Object(dict):
            type = "MESH"
            children = []
            data = SimpleNamespace(vertices=[1, 2, 3], polygons=[1], name="Hall")
            material_slots = [SimpleNamespace(material=SimpleNamespace(name="Local", node_tree=None))]

        obj = Object(blendity_id=41, blendity_vg1='{"version":1,"groups":[{"enabled":true,"group":"7","members":[{"owner":"41"}]}]}')
        scene = SimpleNamespace(objects=[obj], render=SimpleNamespace(engine="CYCLES"))
        saved = module.inspect(scene)
        self.assertTrue(saved["groups"][0].startswith("7:41:"))
        self.assertEqual(saved["meshes"][0]["lods"], [3])
        self.assertEqual(saved["meshes"][0]["materials"], ["Local"])
        plan = dict(PLAN, target="blender", bindings=[], actions=[], native=saved)
        result = dict(saved, target="blender", nonce="new", metadata=True, preview=True)
        native_check.compare(plan, result, "new")
        obj["blendity_id"] = 42
        with self.assertRaises(ValueError):
            module.inspect(scene)
        obj["blendity_vg1"] = obj["blendity_vg1"].replace('{"owner":"41"}', "")
        with self.assertRaises(ValueError):
            module.inspect(scene)
