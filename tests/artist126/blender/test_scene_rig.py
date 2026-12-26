# SPDX-License-Identifier: GPL-2.0-or-later
"""Receiver policy checks with the native Blender calls replaced by test doubles."""
from importlib import import_module
from pathlib import Path
import sys
from types import SimpleNamespace
import unittest
from unittest.mock import MagicMock, Mock, patch

from scene_fixture import MESH, room_glb


class SceneRigTests(unittest.TestCase):
    def setUp(self):
        self.bpy = bpy = MagicMock()
        bpy.types = SimpleNamespace(Panel=object, AddonPreferences=object, Operator=object)
        bpy.app.handlers.persistent = lambda f: f
        bpy.context.mode = "EDIT_MESH"
        self.enterContext(patch.dict(sys.modules, {"bpy": bpy, "mathutils": MagicMock()}))
        bridge = Path(__file__).resolve().parents[3] / "bridges/blender"
        self.enterContext(patch.object(sys, "path", [str(bridge), *sys.path]))
        self.apply = import_module("blendity_livelink.apply")
        self.receiver = self.apply.Applier.__new__(self.apply.Applier)
        self.receiver._get = Mock(return_value=SimpleNamespace(type="MESH", data=SimpleNamespace(materials=[])))
        self.receiver.slots = {}
        self.receiver.pending_skins = {}
        self.receiver.shape_weights = {}
        self.enterContext(patch.object(self.apply, "mesh_assets", None))

    def test_rig_payload_requires_matching_header_declarations(self):
        md = self.apply.MeshData(room_glb(rig=True), MESH["verts"])
        for header in (MESH, dict(MESH, shapes=["Raise"]), dict(MESH, skin={"joints": [3]})):
            with self.subTest(header=header.keys()), self.assertRaises(ValueError):
                self.apply._validate_rig(md, header)

    def test_malformed_packet_cannot_cancel_a_valid_deferred_rig(self):
        mesh = dict(MESH, shapes=["Raise"], skin={"joints": [3]})
        attachment = room_glb(rig=True)
        self.receiver.on_mesh(mesh, attachment)
        self.assertEqual(self.receiver.pending_skins[MESH["id"]], (mesh, attachment))
        with self.assertRaises(ValueError):
            self.receiver.on_mesh(dict(mesh, topology="truncated"), attachment[:-1])
        self.assertEqual(self.receiver.pending_skins.get(MESH["id"]), (mesh, attachment))

    def test_bad_face_slot_cannot_replace_a_valid_deferred_rig(self):
        mesh = dict(MESH, shapes=["Raise"], skin={"joints": [3]})
        attachment = room_glb(rig=True)
        self.receiver.slots[MESH["id"]] = [101, 102]
        self.receiver.on_mesh(mesh, attachment)
        with self.assertRaisesRegex(ValueError, "missing material slot"):
            self.receiver.on_mesh(dict(mesh, topology="bad-slot"), room_glb(rig=True, failure="missing_slot"))
        self.assertEqual(self.receiver.pending_skins[MESH["id"]], (mesh, attachment))

    def test_deferred_owner_failure_does_not_discard_unrelated_work(self):
        self.bpy.context.mode = "OBJECT"
        other = MESH["id"] + 1
        mesh = dict(MESH, shapes=["Raise"], skin={"joints": [3]})
        attachment = room_glb(rig=True)
        self.receiver.pending_skins.update({MESH["id"]: (mesh, attachment), other: (dict(mesh, id=other), attachment)})
        committed = []

        def install(obj, md, msg, att, rests, materials, weights):
            if msg["id"] == MESH["id"]:
                self.assertIn(other, self.receiver.pending_skins)
                raise RuntimeError("staged armature write failed")
            committed.append(msg["id"])

        self.receiver._install_mesh = Mock(side_effect=install)
        self.receiver._lod_materials = Mock()
        with patch("builtins.print"):
            self.receiver.flush_skins()
        self.assertEqual(committed, [other])
        self.assertEqual(self.receiver.pending_skins, {})
        self.assertIn("staged armature write failed", self.receiver.status125)

    def test_invalid_scalar_weights_do_not_change_pending_or_native_values(self):
        key = SimpleNamespace(value=.375)
        self.receiver._get.return_value.data = SimpleNamespace(
            shape_keys=SimpleNamespace(key_blocks=[SimpleNamespace(value=0), key]))
        id_ = MESH["id"]
        self.receiver.shape_weights[id_] = [.375]
        for invalid in ([float("nan")], [True], "0.5", [10**400]):
            with self.subTest(kind=type(invalid).__name__), self.assertRaises(ValueError):
                self.receiver.on_weights(dict(id=id_, weights=invalid), b"")
            self.assertEqual(key.value, .375)
            self.assertEqual(self.receiver.shape_weights[id_], [.375])
        self.receiver.on_weights(dict(id=id_, weights=[.5]), b"")
        self.assertEqual(key.value, .5)
        self.assertEqual(self.receiver.shape_weights[id_], [.5])


if __name__ == "__main__":
    unittest.main()
