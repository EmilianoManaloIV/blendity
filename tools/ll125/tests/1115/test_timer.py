# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the add-on timer without opening an editor or network connection."""
import importlib
from pathlib import Path
import sys
from types import SimpleNamespace
import unittest
from unittest.mock import MagicMock, Mock, patch

ROOT = Path(__file__).resolve().parents[4]


class Children(list):
    def link(self, item):
        if self.get(item.name) is not None:
            item.name += f".{len(self):03d}"
        self.append(item)

    def get(self, name):
        return next((item for item in self if item.name == name), None)


class Collection(dict):
    library = None
    users = 1

    def __init__(self, name):
        super().__init__()
        self.name = name
        self.objects = Children()


def scene():
    return SimpleNamespace(collection=SimpleNamespace(children=Children()), keys=lambda: ())


class Timer(unittest.TestCase):
    def setUp(self):
        self.bpy = bpy = MagicMock()
        bpy.types = SimpleNamespace(Panel=object, AddonPreferences=object, Operator=object)
        bpy.app.handlers.persistent = lambda f: f
        bpy.data.collections.new = Collection
        bpy.context.scene = scene()
        bpy.context.mode = "OBJECT"
        self.enterContext(patch.dict(sys.modules, {"bpy": bpy, "numpy": MagicMock(), "mathutils": MagicMock()}))
        self.enterContext(patch.object(sys, "path", [str(ROOT / "bridges/blender")] + sys.path))
        self.addon = importlib.import_module("blendity_livelink")
        self.link = self.addon.LINK = self.addon._Link()
        self.link.destination = bpy.context.scene
        self.link.session = self.addon._stream.Session("test", {})
        self.link.sock = Mock()
        self.link.sock.recv.side_effect = BlockingIOError

    def test_edit_resume_and_undo(self):
        self.bpy.context.mode = "EDIT_MESH"
        self.link.stream.feed(b'{"t":"play","playing":true}\n')
        self.link.tick()
        self.assertIsNone(self.link.applier)
        self.link.sock.recv.assert_not_called()
        self.bpy.context.mode = "OBJECT"
        self.link.tick()
        self.assertTrue(self.link.applier.playing)
        self.assertEqual(self.link.messages, 1)
        self.link.endpoint = (40100, "Room")
        self.addon._before_history()
        self.assertIsNone(self.link.applier)
        with patch.object(self.link, "connect") as connect:
            self.addon.try_auto_connect()
            connect.assert_called_once_with(40100, "Room")
        self.addon._on_load_pre()
        self.assertIsNone(self.link.resume)

    def test_scene_local_reuse_and_switch(self):
        children = self.bpy.context.scene.collection.children
        local = Collection("Blendity Live Link")
        children.link(local)
        self.link.tick()
        mirror = self.link.applier.collection
        self.assertIsNot(local, mirror)
        self.assertIs(self.addon._apply.Applier(self.link.destination).collection, mirror)
        mirror.users = 2
        self.assertIsNot(self.addon._apply.Applier(self.link.destination).collection, mirror)
        self.bpy.context.scene = scene()
        self.link.stream.feed(b'{"t":"sync"}\n')
        self.link.tick()
        self.assertIsNone(self.link.sock)
        self.assertEqual(self.link.stream.pending_bytes(), 0)
        self.assertEqual(self.bpy.context.scene.collection.children, [])

    def test_new_objects_cannot_enter_shared_collection(self):
        self.link.tick()
        self.link.applier.collection.users = 2
        self.link.stream.feed(b'{"t":"object","id":5}\n')
        self.link.tick()
        self.assertIsNone(self.link.sock)
        self.bpy.data.objects.new.assert_not_called()

    def test_moved_object_and_shared_assets(self):
        self.link.tick()
        target = self.link.applier
        mat = SimpleNamespace(users=2)
        mesh = SimpleNamespace(users=1, materials=MagicMock())
        obj = SimpleNamespace(library=None, name="Managed", users=1, type="MESH", data=mesh,
                              material_slots=[SimpleNamespace(material=mat, link="DATA")])
        target.collection.objects.link(obj)
        target.objects[5] = obj
        self.assertFalse(target._exclusive_material(mat))
        mat.users = 1
        self.assertTrue(target._exclusive_material(mat))
        mesh.users = 2
        self.assertFalse(target._exclusive_material(mat))
        target.slots[5] = [7]
        target._assign_materials(5)
        mesh.materials.clear.assert_not_called()
        target.collection.objects.clear()
        target.on_delete({"id": 5}, b"")
        self.bpy.data.objects.remove.assert_not_called()
        self.assertNotIn(5, target.objects)

    def test_invalid_announcement_preserves_handlers(self):
        self.link.tick()
        module = Mock()
        self.link.modules.append(module)
        self.link.session.binding = {"peer": "test", "scene": "room", "session": "old"}
        self.link.stream.feed(b'{"t":"ll125","peer":"other","scene":"a","session":"new","ready":true,"v":1}\n')
        self.link.tick()
        self.assertEqual(self.link.messages, 1)
        module.reset125.assert_not_called()
        self.assertEqual(self.link.session.binding["session"], "old")

    def test_fixture(self):
        wire = self.link.stream
        wire.feed((ROOT / "tests/fixtures/livelink_stream.bin").read_bytes())
        self.assertGreater(len(list(wire.messages())), 20)
        self.assertEqual(wire.pending_bytes(), 0)


if __name__ == "__main__":
    unittest.main()
