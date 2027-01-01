# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline receiver tests. Only Blender ID allocation and RNA access are doubled."""
import json
from pathlib import Path
import sys
from types import SimpleNamespace
import unittest
from unittest.mock import MagicMock, patch

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tests/artist126/blender"))
from scene_fixture import MESH, room_glb, deform


class Mesh(dict):
    library = override_library = shape_keys = None
    is_editmode = False
    users = 0
    use_fake_user = False
    materials = ()
    name_full = "Room"

    def __init__(self):
        super().__init__()
        self.vertices = MagicMock()
        self.vertices.__len__.return_value = 6
        self.co = np.zeros(18, np.float32)
        self.vertices.foreach_get.side_effect = lambda name, out: np.copyto(out, self.co)
        self.vertices.foreach_set.side_effect = lambda name, data: np.copyto(self.co, data)

    def update(self):
        pass

    def copy(self):
        result = Mesh()
        result.update_props(self)
        result.co[:] = self.co
        return result

    update_props = dict.update
    __eq__ = object.__eq__
    __ne__ = object.__ne__


class Placement(dict):
    type = "MESH"
    mode = "OBJECT"
    users_collection = (1,)
    library = override_library = None
    modifiers = vertex_groups = material_slots = ()
    _data = None

    @property
    def data(self):
        return self._data

    @data.setter
    def data(self, mesh):
        if self._data is not None:
            self._data.users -= 1
        self._data = mesh
        mesh.users += 1


class ManagedGeometry(unittest.TestCase):
    def setUp(self):
        bpy = MagicMock()
        bpy.types = SimpleNamespace(Panel=object, AddonPreferences=object, Operator=object)
        bpy.app.handlers.persistent = lambda f: f
        self.enterContext(patch.dict(sys.modules, {"bpy": bpy, "mathutils": MagicMock()}))
        from blendity_livelink import apply, sync126, managed_geometry as g
        self.g = g
        self.sync = sync126
        self.mirror = sync126.Mirror("p/b/s")
        target = self.target = apply.Applier.__new__(apply.Applier)
        target.pair, target.catalog126 = "p/b/s", True
        target.objects, target.collection, target.slots, target.counts = {}, {}, {}, {}
        target._get = target.objects.get
        self.enterContext(patch.object(apply, "_geometry_stamp", lambda m: m.co.tobytes().hex()))
        self.enterContext(patch.object(g.catalog, "fingerprint", lambda m: m.co.tobytes().hex()))
        self.enterContext(patch.object(g.catalog, "eligible", lambda m, item: item["stamp"] == m.co.tobytes().hex()))
        self.enterContext(patch.object(apply, "_stage_mesh", self.stage))
        target.collection[g.catalog.DEST] = "destination"
        self.remove = bpy.data.meshes.remove
        for oid in (17, 18):
            obj = Placement(blendity_id=str(oid), blendity_owner126=str(oid))
            obj.name = "Room"
            obj.data = self.stage(obj.name, None, [])
            g.assets.bind_generated(obj)
            g.catalog.mark(target, obj.data, "Meshes", oid, placeholder=True)
            target.collection[sync126.PREFIX + str(oid)] = json.dumps(dict(token=str(oid), state="live"))
            target.objects[oid] = obj
        self.a, self.b = target.objects.values()

    def stage(self, name, md, materials):
        mesh = Mesh()
        self.g.assets.mark_generated(mesh)
        if md is not None:
            mesh.co[:] = self.g.apply.to_blender(md.co).ravel()
        if md is None:
            mesh.vertices.__len__.return_value = 0
        return mesh

    def send(self, oid=17, x=0, mode="follow", rev=None, **options):
        msg = dict(MESH, id=oid, meshSource="mesh_17", instanceMode=mode)
        if rev is not None:
            msg["revision126"] = dict(type="revision126", project="p", branch="b", scene="s",
                                      object=str(oid), component="mesh", asset="", op="final", revision=str(rev))
            self.mirror.revision(self.target, msg, room_glb(x, **options))
        else:
            self.mirror.exact(self.target, msg, room_glb(x, **options))

    def test_placement_follows_in_place_freezes_rejoins_and_unlinks_permanently(self):
        self.send()
        active = self.a.data
        self.send(18)
        self.assertIs(active, self.b.data)
        self.send(x=.25, rev=5)
        self.assertIs(active, self.a.data)
        self.assertEqual(active.co[0], .25)
        with self.assertRaises(ValueError):
            self.send(x=.5, rev=4)
        self.send(18, mode="frozen")
        frozen = self.b.data
        self.assertIsNot(active, frozen)
        self.assertNotEqual(active[self.g.assets._BINDING], frozen[self.g.assets._BINDING])
        msg, att = deform(.5)
        self.mirror.exact(self.target, dict(msg, meshSource="mesh_17"), att)
        self.assertEqual((active.co[0], frozen.co[0]), (.5, .25))
        self.send(18)
        self.assertIs(self.b.data, active)
        self.assertEqual(active.co[0], .5)
        self.send(18, mode="unlinked", rev=7)
        self.send(18, x=.75, rev=8)
        self.send(x=.125)
        self.assertEqual(self.b.data.co[0], .5)
        self.assertEqual(self.a.data.co[0], .125)

    def test_follower_deform_and_layout_cannot_replace_the_active_source(self):
        self.send(x=.5)
        self.send(18)
        active = self.a.data
        msg, att = deform(.25)
        self.mirror.exact(self.target, dict(msg, id=18, meshSource="mesh_17"), att)
        self.send(18, x=.125, uv2=False)
        self.assertIs(self.b.data, active)
        self.assertEqual(active.co[0], .5)

    def test_source_arriving_after_its_follower_sets_the_shared_geometry(self):
        self.send(18, x=.25)
        self.send(x=.5)
        self.assertIs(self.a.data, self.b.data)
        self.assertEqual(self.b.data.co[0], .5)

    def test_external_link_and_modifiers_survive_a_replacement(self):
        self.send()
        self.send(18)
        self.b.modifiers = [SimpleNamespace(type="BEVEL")]
        external = Placement()
        external.data = self.a.data
        self.remove.reset_mock()
        self.send(x=.25)
        self.assertIs(self.a.data, self.b.data)
        self.assertIsNot(self.a.data, external.data)
        self.assertEqual(external.data.co[0], 0)
        self.assertEqual(self.b.modifiers[0].type, "BEVEL")
        self.remove.assert_not_called()
        self.send(x=.5, uv2=False)
        self.assertIs(self.a.data, self.b.data)
        self.assertNotEqual(self.a.data.co[0], external.data.co[0])

    def test_archiving_one_placement_keeps_its_snapshot_and_the_other_live(self):
        self.send()
        self.send(18)
        self.b.hide_viewport = self.b.hide_render = False

        def root(kind, op, rev):
            header = dict(type="revision126", project="p", branch="b", scene="s", object="18",
                          component="root", asset="", op=op, revision=rev)
            self.mirror.revision(self.target, dict(t=kind, id=18, revision126=header), b"")

        root("delete", "delete", "2")
        self.assertTrue(self.b.hide_viewport)
        self.send(x=.5)
        self.assertEqual(self.b.data.co[0], 0)
        root("restore126", "restore", "3")
        self.assertFalse(self.b.hide_viewport)
        self.send(18, rev=4)
        self.assertIs(self.b.data, self.a.data)
        self.assertEqual(self.b.data.co[0], .5)

    def test_failed_catalog_write_restores_positions_and_ownership(self):
        self.send()
        self.send(18)
        previous = dict(self.a.data)
        with patch.object(self.g.catalog, "changed", side_effect=RuntimeError("write failed")):
            with self.assertRaises(RuntimeError):
                self.send(x=.25)
        self.assertEqual(dict(self.a.data), previous)
        self.assertEqual(self.b.data.co[0], 0)
        self.send(x=.25)
        self.assertEqual(self.b.data.co[0], .25)

    def test_local_rig_edit_and_corrupt_source_stop_shared_write(self):
        self.send()
        self.send(18)
        self.b.modifiers = [SimpleNamespace(type="ARMATURE")]
        with self.assertRaises(ValueError):
            self.send(x=.25)
        self.b.modifiers = []
        self.b.vertex_groups = ["Local"]
        with self.assertRaises(ValueError):
            self.send(x=.25)
        self.b.vertex_groups = []
        self.b["blendity_owner126"] = "wrong"
        with self.assertRaises(ValueError):
            self.send(x=.25)
        self.assertEqual(self.a.data.co[0], 0)

    def test_history_receipt_follows_verified_final_and_never_stale_or_wrong_source(self):
        hello = self.sync.hello("Blender", "peer", "p/b/s")
        self.assertIn("history127=1", json.loads(hello)["ll125"])
        self.send()
        binding = dict(peer="peer", scene="s", session="session")
        self.mirror.binding = self.target.binding = binding
        self.target.collection[self.sync.PAIR] = "p/b/s"
        self.mirror.history = True
        session = SimpleNamespace(binding=binding, outgoing=bytearray())
        revision = dict(type="revision126", project="p", branch="b", scene="s", object="17",
                        component="mesh", asset="", op="final", revision="7")
        msg = dict(MESH, id=17, meshSource="mesh_17", instanceMode="follow", history127=True,
                   revision126=revision, **binding)
        probe = dict(msg, prepare127=True, revision126=dict(revision, op="preview"))
        prior = self.target.collection[self.sync.PREFIX + "17"]
        for attempt in range(2):  # The first preparation receipt is lost.
            self.mirror._dispatch(session, self.target, probe, room_glb(.25))
            self.assertEqual(self.a.data.co[0], 0)
            self.assertEqual(self.target.collection[self.sync.PREFIX + "17"], prior)
            self.assertEqual(json.loads(session.outgoing), dict(binding, t="ll125_ack", v=1, version=1,
                             feature="history127", owner="17", revision="7", status="prepared"))
            session.outgoing.clear()
        with self.assertRaises(ValueError):
            self.mirror._dispatch(session, self.target, probe, room_glb(.5, failure="position"))
        self.assertFalse(session.outgoing)
        self.mirror._dispatch(session, self.target, msg, room_glb(.25))
        self.assertEqual(self.a.data.co[0], .25)
        record = json.loads(self.target.collection[self.sync.PREFIX + "17"])
        self.assertEqual(record["stamps"]["mesh"], [7, "final"])
        self.assertEqual(json.loads(session.outgoing), dict(binding, t="ll125_ack", v=1, version=1,
                         feature="history127", owner="17", revision="7", status="applied"))
        session.outgoing.clear()
        fresh = dict(msg, revision126=dict(revision, revision="8"))
        for frame, data in ((msg, room_glb(.5)), (dict(fresh, meshSource="mesh_18"), room_glb(.5)),
                            (dict(fresh, peer="wrong"), room_glb(.5)), (fresh, room_glb(.5, failure="position"))):
            with self.assertRaises(ValueError):
                self.mirror._dispatch(session, self.target, frame, data)
            self.assertFalse(session.outgoing)
            self.assertEqual(self.a.data.co[0], .25)

    def test_refusal_after_prepare_is_terminal_even_if_removed_mesh_returns(self):
        self.send()
        binding = dict(peer="peer", scene="s", session="session")
        self.mirror.binding = self.target.binding = binding
        self.target.collection[self.sync.PAIR] = "p/b/s"
        self.mirror.history = True
        session = SimpleNamespace(binding=binding, outgoing=bytearray())
        revision = dict(type="revision126", project="p", branch="b", scene="s", object="17",
                        component="mesh", asset="", op="final", revision="7")
        final = dict(MESH, id=17, meshSource="mesh_17", instanceMode="follow", history127=True,
                     guard127=True, revision126=revision, **binding)
        probe = dict(final, prepare127=True, revision126=dict(revision, op="preview"))
        self.mirror._dispatch(session, self.target, probe, room_glb(.25))
        self.assertEqual(json.loads(session.outgoing)["phase"], "prepare")
        self.target.objects.pop(17)
        for _ in range(2):
            session.outgoing.clear()
            self.mirror._dispatch(session, self.target, final, room_glb(.25))
            self.assertEqual(json.loads(session.outgoing), dict(binding, t="ll125_ack", v=1, version=1,
                             feature="history127", owner="17", revision="7", status="rejected", phase="final"))
            self.target.objects[17] = self.a
            self.assertEqual(self.a.data.co[0], 0)

    def test_malformed_routing_and_attachment_preserve_live_data(self):
        self.send()
        for change in (dict(meshSource="mesh_00"), dict(meshSource="mesh_18446744073709551616"),
                       dict(instanceMode="unknown"), dict(level=True), dict(level=1)):
            with self.assertRaises(ValueError):
                self.g.route(dict(dict(meshSource="mesh_17"), **change))
        with self.assertRaises(ValueError):
            self.send(x=.5, failure="position")
        self.assertEqual(self.a.data.co[0], 0)
        self.assertIn("managed127=1", json.loads(self.sync.hello("Blender", "peer", "p/b/s"))["ll125"])


if __name__ == "__main__":
    unittest.main()
