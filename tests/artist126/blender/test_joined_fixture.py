# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the joined probe packet with production decoders and no Blender runtime."""
from importlib import import_module
from pathlib import Path
import sys
from types import SimpleNamespace
import unittest
from unittest.mock import MagicMock, patch

import numpy as np


class JoinedFixtureTests(unittest.TestCase):
    def setUp(self):
        bpy = MagicMock()
        bpy.types = SimpleNamespace(Panel=object, AddonPreferences=object, Operator=object)
        bpy.app.handlers.persistent = lambda f: f
        self.enterContext(patch.dict(sys.modules, {"bpy": bpy, "mathutils": MagicMock()}))
        probe = Path(__file__).resolve().parents[3] / "tools/ll125/tests/1115"
        self.enterContext(patch.object(sys, "path", [str(probe), *sys.path]))
        joined = import_module("joined_probe")
        self.apply = import_module("blendity_livelink.apply")
        self.obj, self.header, self.data = joined.joined_packet(
            dict(position=[0, 0, 0], rotation=[0, 0, 0, 1], scale=[1, 1, 1]))
        self.rig = self.apply.MeshData(joined.fixture(), 4)

    def test_both_capture_triangles_use_the_declared_receiver_material(self):
        self.assertEqual((self.obj["id"], self.obj["kind"], self.obj["materials"]), (3, "mesh", [9]))
        self.assertEqual(self.header, dict(t="mesh", id=3, verts=4, topology=1))
        md = self.apply.MeshData(self.data, self.header["verts"])
        self.assertEqual(self.apply._validate_rig(md, self.header), [])
        self.apply._validate_mesh_slots(md, self.obj["materials"])
        self.assertEqual(md.slots.tolist(), [0, 0])
        self.assertTrue(md.has_uv)
        self.assertIsNotNone(md.uv2)
        for field in ("loops", "co", "normals", "uv", "uv2"):
            with self.subTest(field=field):
                np.testing.assert_array_equal(getattr(md, field), getattr(self.rig, field))

    def test_default_asset_still_rejects_the_static_header_and_single_slot(self):
        self.assertEqual(self.rig.slots.tolist(), [2, 3])
        self.assertEqual(len(self.rig.targets), 1)
        self.assertIsNotNone(self.rig.joints)
        self.assertIsNotNone(self.rig.inverse_binds)
        with self.assertRaisesRegex(ValueError, "shape declaration"):
            self.apply._validate_rig(self.rig, self.header)
        with self.assertRaisesRegex(ValueError, "skin declaration"):
            self.apply._validate_rig(self.rig, dict(self.header, shapes=["Raise"]))
        with self.assertRaisesRegex(ValueError, "missing material slot"):
            self.apply._validate_mesh_slots(self.rig, self.obj["materials"])


if __name__ == "__main__":
    unittest.main()
