# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the paired dispatcher and recovery controls with disposable native ID doubles."""
from copy import deepcopy
from importlib import import_module
import json
from pathlib import Path
import sys
from types import SimpleNamespace as NS
import unittest
from unittest.mock import MagicMock, Mock, patch

import numpy as np

ROOT = Path(__file__).resolve().parents[3]
with patch.object(sys, "path", [str(ROOT / "tests/artist126/blender"), *sys.path]):
    from scene_fixture import MESH, OBJECT, room_glb

SCOPE = dict(project="p", branch="b", scene="s")
PAIR = "p/b/s"
PEER = "blender-a"
DAY = 86400
NOW = 2000000


class Native(dict):
    library = override_library = animation_data = asset_data = shape_keys = None
    is_editmode = has_custom_normals = False
    users = 1

    def __init__(self, name):
        super().__init__()
        self.name = self.name_full = name

    def __eq__(self, other):
        return self is other

    def __ne__(self, other):
        return self is not other

    def as_pointer(self):
        return id(self)


class DataBlocks(list):
    def get(self, name):
        return next((data for data in self if data.name == name), None)

    def new(self, name):
        data = Native(name)
        data.objects = DataBlocks()
        self.append(data)
        return data

    def link(self, data):
        self.append(data)


class MeshBlocks(DataBlocks):
    interrupted = False

    def remove(self, mesh, *, do_unlink=True):
        if self.interrupted or mesh.users:
            raise RuntimeError("Native removal interrupted or still in use")
        super().remove(mesh)


class Vectors(list):
    def foreach_get(self, field, destination):
        destination[:] = np.asarray([getattr(item, field) for item in self]).ravel()


class Mesh(Native):
    remesh_voxel_size = 0.1
    bl_rna = NS(properties=[NS(identifier="remesh_voxel_size", type="FLOAT", is_readonly=False)])
    use_fake_user = False
    use_auto_texspace = True
    texspace_location = (0, 0, 0)
    texspace_size = (1, 1, 1)

    def __init__(self, name, md=None, materials=()):
        super().__init__(name)
        self.object_users = 0
        self.materials = list(materials)
        self.vertices = Vectors(NS(co=list(point), groups=[]) for point in (() if md is None else md.co))
        self.edges = Vectors()
        self.loops = Vectors(NS(vertex_index=int(v), edge_index=i) for i, v in enumerate(() if md is None else md.loops))
        self.polygons = Vectors(NS(material_index=int(slot), loop_start=i * 3, loop_total=3)
                                for i, slot in enumerate(() if md is None else md.slots))
        self.uv_layers = Vectors()
        self.uv_layers.active_index = 0
        self.attributes = [NS(name="position", domain="POINT", data_type="FLOAT_VECTOR",
                              data=Vectors(NS(vector=vertex.co) for vertex in self.vertices))]

    @property
    def users(self):
        return self.object_users + int(self.use_fake_user)


class Object(Native):
    type = "MESH"
    hide_viewport = hide_render = False

    def __init__(self, name, mesh, collection, scene):
        super().__init__(name)
        self._data = None
        self.data = mesh
        self.users_scene = [scene]
        self.users_collection = [collection]
        self.modifiers = []

    @property
    def data(self):
        return self._data

    @data.setter
    def data(self, mesh):
        if self._data is not None:
            self._data.object_users -= 1
        if mesh is not None:
            mesh.object_users += 1
        self._data = mesh

    @property
    def material_slots(self):
        return [NS(material=mat, link="DATA") for mat in self.data.materials]


class BlenderCatalog(unittest.TestCase):
    def setUp(self):
        bpy = MagicMock()
        bpy.types = NS(Panel=object, AddonPreferences=object, Operator=object, SpaceView3D=MagicMock())
        bpy.app.handlers.persistent = lambda f: f
        bpy.context.mode = "OBJECT"
        self.enterContext(patch.dict(sys.modules, {"bpy": bpy, "mathutils": MagicMock()}))
        self.enterContext(patch.object(sys, "path", [str(ROOT / "bridges/blender"), *sys.path]))
        self.bridge = import_module("blendity_livelink")
        self.apply = self.bridge._apply
        self.sync = self.bridge.sync126
        self.catalog = self.sync.catalog126
        for module in (self.bridge, self.apply, self.catalog):
            self.enterContext(patch.object(module, "bpy", bpy))
        self.clock = self.enterContext(patch.object(self.catalog.time, "time", return_value=NOW))
        self.enterContext(patch.object(self.apply, "_stage_mesh", side_effect=self.stage_mesh))
        self.enterContext(patch.object(self.bridge, "_pair", return_value=PAIR))
        self.data = NS(collections=DataBlocks(), meshes=MeshBlocks(), materials=DataBlocks(),
                       images=DataBlocks(), objects=DataBlocks())
        self.bpy = bpy
        self.scene = Native("Disposable scene")
        self.scene.collection = NS(children=DataBlocks())
        self.mode = "protect"
        self.reconnect("socket-1")

    def reconnect(self, session, *, reopen=False):
        if reopen:
            self.data, self.scene = deepcopy((self.data, self.scene))
        self.bpy.data = self.data
        self.target = self.apply.Applier(self.scene, PAIR)
        self.target.on_object = self.create_object
        self.target._lod_materials = Mock()
        self.col = self.target.collection
        self.mirror = self.sync.Mirror(PAIR)
        self.session = self.bridge._stream.Session(PEER, {})
        self.peer = dict(peer=PEER, session=session)
        self.link = self.bridge._Link()
        self.link.sock = Mock()
        self.link.mirror126, self.link.destination = self.mirror, self.scene
        self.link.session, self.link.applier = self.session, self.target
        self.context = NS(scene=self.scene, mode="OBJECT", window_manager=Mock())
        self.context.window_manager.invoke_confirm.return_value = {"RUNNING_MODAL"}

    def stage_mesh(self, name, md, materials):
        mesh = Mesh(f"{name}.{len(self.data.meshes):03}", md, materials)
        self.apply.mesh_assets.mark_generated(mesh)
        self.data.meshes.append(mesh)
        return mesh

    def create_object(self, msg, attachment):
        oid = msg["id"]
        if self.target._get(oid) is None:
            obj = Object(msg["name"], self.stage_mesh(msg["name"], None, []), self.col, self.scene)
            self.catalog.mark(self.target, obj.data, "Meshes", oid, placeholder=True)
            obj.update(blendity_id=oid, blendity_kind="mesh")
            self.col.objects.append(obj)
            self.data.objects.append(obj)
            self.target.objects[oid] = obj
        self.target.slots[oid] = msg["materials"]

    def send(self, kind, attachment=b"", **fields):
        self.mirror.dispatch(self.session, self.target, dict(t=kind, **fields), attachment)

    def handshake(self, mode="protect"):
        self.mode = mode
        self.send("ll125", v=1, ready=True, scene=SCOPE["scene"], **self.peer)
        self.send("sync126", mode=mode, **SCOPE, **self.peer)

    def snapshot(self, *, end=True):
        self.send("sync")
        self.mirror.dispatch(self.session, self.target, OBJECT, b"")
        if end:
            self.send("sync_end")

    def mesh(self, x, rev):
        header = dict(type="revision126", object="17", component="mesh", asset="", op="final",
                      revision=str(rev), **SCOPE)
        msg = dict(MESH, revision126=header, **self.peer)
        self.mirror.dispatch(self.session, self.target, msg, room_glb(x=x))
        return self.target._get(17).data

    def inventory(self, rev, **changes):
        msg = dict(catalog126=1, mode=self.mode, revision=str(rev), objects=["17"], **SCOPE, **self.peer)
        self.send("inventory126", **dict(msg, **changes))

    def wire(self):
        lines = [json.loads(line) for line in self.session.outgoing.splitlines()]
        self.session.outgoing.clear()
        return lines

    def started(self, mode="protect", **preferences):
        self.handshake(mode)
        self.snapshot()
        mesh = self.mesh(0, 1)
        self.inventory(10, **preferences)
        return mesh

    def recoverable(self, **preferences):
        old = self.started(**preferences)
        self.mesh(0.25, 2)
        self.inventory(11, **preferences)
        return old, json.loads(old[self.catalog.TAG])["id"]

    def locally_remove(self):
        obj = self.target._get(17)
        self.col.objects.remove(obj)
        self.data.objects.remove(obj)
        obj.data = None
        self.mirror.tick(self.target)

    def missing_choice(self, choice):
        op = self.bridge.BLENDITY_OT_missing()
        op.owner, op.choice = "17", choice
        op.report = Mock()
        return self.execute(op)

    def operator(self, action, key=""):
        op = self.bridge.BLENDITY_OT_catalog()
        op.action, op.key = action, str(key)
        op.ticket = json.dumps(self.mirror.catalog.receipt)
        op.report = Mock()
        return op

    def execute(self, op, *, confirm=False):
        with patch.object(self.bridge, "LINK", self.link):
            if confirm:
                self.assertEqual(op.invoke(self.context, None), {"RUNNING_MODAL"})
            return op.execute(self.context)

    def test_ready_inventory_uses_same_destination_and_generated_mesh_identity_after_reopen(self):
        mesh = self.started()
        destination = self.col[self.catalog.DEST]
        [ready] = self.wire()
        self.assertEqual(ready, dict(t="catalog126", v=1, action="ready", destination=destination,
                                     revision="10", **SCOPE, **self.peer))
        folders = json.loads(self.col[self.catalog.INDEX])["folders"]
        self.assertEqual(set(folders), {"Meshes", "Materials", "Textures", "Recovery"})
        [asset] = folders["Meshes"]
        row = folders["Meshes"][asset]
        self.assertEqual(row["origin"], "17")
        self.assertEqual(row["users"], [[self.scene.name, OBJECT["name"], "17"]])
        self.reconnect("socket-2", reopen=True)
        self.assertIsNot(self.target._get(17).data, mesh)
        self.handshake()
        self.snapshot()
        self.inventory(11)
        self.assertEqual(self.wire()[0]["destination"], destination)
        self.assertIn(asset, json.loads(self.col[self.catalog.INDEX])["folders"]["Meshes"])

    def test_partial_and_wrong_scope_inventory_do_not_consume_revision_or_authorize_cleanup(self):
        old = self.started()
        self.wire()
        self.mesh(0.25, 2)
        self.snapshot(end=False)
        for changes in (dict(project="other"), dict(session="other"), {}):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                self.inventory(11, **changes)
            self.assertEqual(self.wire(), [])
            self.assertEqual(json.loads(self.col[self.sync.INVENTORY])[0], 10)
            self.assertIsNone(self.mirror.catalog.receipt)
            self.assertIn(old, self.data.meshes)
        self.snapshot()
        self.inventory(11)
        self.assertEqual([msg["action"] for msg in self.wire()], ["ready"])
        with self.assertRaises(ValueError):
            self.inventory(11)
        self.assertEqual(self.wire(), [])

    def test_source_absence_never_manufactures_local_removal_or_purges_existing_data(self):
        mesh = self.started("two_way")
        owner = self.target._get(17)
        self.wire()
        self.send("sync")
        self.send("sync_end")
        self.inventory(11, objects=[])
        self.assertEqual(self.wire()[0]["action"], "ready")
        self.assertIs(self.target._get(17), owner)
        self.assertIs(owner.data, mesh)
        self.assertNotIn(17, self.mirror.missing)
        self.assertEqual(self.execute(self.operator("reverse", 17), confirm=True), {"CANCELLED"})
        self.assertEqual(self.wire(), [])

    def test_protected_unlink_is_explicit_and_survives_reopen(self):
        self.started()
        self.assertEqual(self.missing_choice("unlink"), {"CANCELLED"})
        self.locally_remove()
        self.assertIn(17, self.mirror.missing)
        self.assertFalse(self.mirror.reconnect)
        self.assertEqual(self.missing_choice("unlink"), {"FINISHED"})
        self.reconnect("socket-2", reopen=True)
        self.handshake()
        self.snapshot()
        self.inventory(11)
        self.assertIsNone(self.target._get(17))
        self.assertEqual(json.loads(self.col[self.sync.PREFIX + "17"])["state"], "unlink")
        self.assertEqual([msg["action"] for msg in self.wire()], ["ready"])

    def test_protected_restore_replays_only_after_local_choice(self):
        self.started()
        self.locally_remove()
        self.assertFalse(self.mirror.reconnect)
        self.assertEqual(self.missing_choice("restore"), {"FINISHED"})
        self.assertTrue(self.mirror.reconnect)
        self.reconnect("socket-2", reopen=True)
        self.handshake()
        self.snapshot()
        self.inventory(11)
        self.assertIsNotNone(self.target._get(17))
        self.assertEqual(json.loads(self.col[self.sync.PREFIX + "17"])["state"], "live")

    def test_automatic_replay_requires_complete_inventory_and_positive_local_loss(self):
        self.started("automatic")
        obj = self.target._get(17)
        self.col.objects.remove(obj)
        self.mirror.tick(self.target)
        self.assertFalse(self.mirror.reconnect)
        self.data.objects.remove(obj)
        obj.data = None
        self.mirror.tick(self.target)
        # A token can be removed by script. Only the actual local event grants auto restore.
        self.assertFalse(self.mirror.reconnect)
        self.assertEqual(self.execute(self.operator("automatic", 17)), {"CANCELLED"})
        self.assertEqual(self.execute(self.operator("automatic", 17), confirm=True), {"FINISHED"})
        self.assertTrue(self.mirror.reconnect)
        self.assertEqual(json.loads(self.col[self.sync.PREFIX + "17"])["state"], "restore")

    def test_reverse_confirmation_and_cancel_preserve_exact_pending_event(self):
        self.started("two_way")
        [ready] = self.wire()
        self.assertEqual(self.execute(self.operator("reverse", 17), confirm=True), {"CANCELLED"})
        self.locally_remove()
        self.assertEqual(self.execute(self.operator("reverse", 17)), {"CANCELLED"})
        op = self.operator("reverse", 17)
        self.assertEqual(self.execute(op, confirm=True), {"FINISHED"})
        self.assertEqual(self.execute(op), {"CANCELLED"})
        [request] = self.wire()
        self.assertEqual(request, dict(ready, action="reverse", owner="17", event="1"))
        self.assertEqual(self.execute(self.operator("cancel")), {"FINISHED"})
        self.assertEqual(self.wire(), [dict(request, action="cancel")])
        # Cancel consumes this removal. Repeating the choice is not another deletion.
        self.assertEqual(self.execute(self.operator("reverse", 17), confirm=True), {"CANCELLED"})
        self.assertEqual(self.wire(), [])
        record = json.loads(self.col[self.sync.PREFIX + "17"])
        self.assertEqual(record["state"], "live")
        self.assertEqual(record["event"], 1)

    def test_committed_inventory_can_retire_replaced_mesh_without_membership_change(self):
        old = self.started()
        self.wire()
        self.mesh(0.25, 2)
        self.mesh(0.5, 3)
        asset = json.loads(old[self.catalog.TAG])["id"]
        self.assertNotIn(asset, self.mirror.catalog.recovery)
        with patch.object(self.catalog.time, "monotonic", return_value=10**12):
            self.mirror.catalog.refresh(self.mirror, self.target, self.session)
        self.assertIn(asset, self.mirror.catalog.recovery)
        self.assertEqual(len(self.mirror.catalog.recovery), 2)
        self.assertIn(asset, json.loads(self.col[self.catalog.INDEX])["folders"]["Recovery"])
        self.assertEqual(self.wire(), [])

    def test_superseded_mesh_is_pinned_across_reopen_and_can_be_restored_with_its_id(self):
        old, asset = self.recoverable()
        self.assertTrue(old.use_fake_user)
        self.assertEqual(old.users, 1)
        self.assertIn(asset, self.mirror.catalog.recovery)
        self.reconnect("socket-2", reopen=True)
        self.assertNotIn(asset, self.mirror.catalog.recovery)
        self.handshake()
        self.snapshot()
        self.inventory(12)
        self.assertEqual(self.execute(self.operator("restore", asset)), {"FINISHED"})
        restored = self.data.meshes.get(old.name)
        self.assertTrue(restored.use_fake_user)
        self.assertEqual(json.loads(restored[self.catalog.TAG])["id"], asset)
        self.assertNotIn(asset, self.mirror.catalog.recovery)
        self.inventory(13)
        self.assertNotIn(asset, self.mirror.catalog.recovery)

    def test_retention_requires_current_confirmation_zero_users_and_successful_native_delete(self):
        old, asset = self.recoverable()
        self.assertEqual(self.mirror.catalog.days, 7)
        self.clock.return_value = NOW + 7 * DAY - 1
        self.assertEqual(self.execute(self.operator("expire", asset), confirm=True), {"CANCELLED"})
        self.clock.return_value += 1
        stale = self.operator("expire", asset)
        with patch.object(self.bridge, "LINK", self.link):
            stale.invoke(self.context, None)
        self.inventory(12)
        self.assertEqual(self.execute(stale), {"CANCELLED"})
        self.assertEqual(self.execute(self.operator("expire", asset)), {"CANCELLED"})
        old.object_users += 1
        self.assertEqual(self.execute(self.operator("expire", asset), confirm=True), {"CANCELLED"})
        old.object_users -= 1
        self.data.meshes.interrupted = True
        self.assertEqual(self.execute(self.operator("expire", asset), confirm=True), {"CANCELLED"})
        self.assertIn(old, self.data.meshes)
        self.assertTrue(old.use_fake_user)
        self.data.meshes.interrupted = False
        self.assertEqual(self.execute(self.operator("expire", asset), confirm=True), {"FINISHED"})
        self.assertNotIn(old, self.data.meshes)

    def test_configured_retention_does_not_allow_expiry_of_artist_edited_content(self):
        old, asset = self.recoverable(retention_days=1)
        self.assertEqual(self.mirror.catalog.days, 1)
        self.clock.return_value = NOW + DAY
        old.vertices[0].co[0] += 1
        self.assertEqual(self.execute(self.operator("expire", asset), confirm=True), {"CANCELLED"})
        self.assertTrue(old.use_fake_user)
        self.assertIn(old, self.data.meshes)

    def test_shared_or_edited_live_mesh_cannot_be_swapped_into_recovery(self):
        live = self.started()
        live.object_users += 1
        with self.assertRaises(ValueError):
            self.mesh(0.25, 2)
        live.object_users -= 1
        live.vertices[0].co[0] += 1
        with self.assertRaises(ValueError):
            self.mesh(0.25, 2)
        self.assertIs(self.target._get(17).data, live)
        self.assertFalse(live.use_fake_user)
        self.assertFalse(self.mirror.catalog.recovery)

    def test_legacy_session_passes_plain_frames_without_emitting_catalog_requests(self):
        legacy = NS(apply=Mock())
        self.session.dispatch(legacy, MESH, b"legacy")
        legacy.apply.assert_called_once_with(MESH, b"legacy")
        self.assertEqual(self.wire(), [])

    def test_unverifiable_native_stamp_refuses_replacement(self):
        live = self.started()
        with patch.object(self.catalog, "fingerprint", return_value=None):
            with self.assertRaises(ValueError):
                self.mesh(0.25, 2)
        self.assertIs(self.target._get(17).data, live)
        self.assertEqual(live.users, 1)

    def test_missing_or_empty_provenance_cannot_impersonate_fresh_placeholder(self):
        live = self.started()
        info = json.loads(live[self.catalog.TAG])
        for change in ({"stamp": None}, {"state": "placeholder"}, None):
            if change:
                live[self.catalog.TAG] = json.dumps(dict(info, **change))
            else:
                del live[self.catalog.TAG]
                live.remesh_voxel_size = 0.024
            with self.assertRaises(ValueError):
                self.mesh(0.25, 2)
            self.assertIs(self.target._get(17).data, live)
            self.assertEqual(live.users, 1)

    def test_render_uv_and_loop_edits_protect_recovered_mesh(self):
        old, key = self.recoverable(retention_days=0)
        old.polygons[0].loop_total += 1
        self.assertEqual(self.execute(self.operator("expire", key), confirm=True), {"CANCELLED"})
        old.polygons[0].loop_total -= 1
        old.uv_layers.extend([NS(name="UV0", active_render=True, active_clone=True),
                              NS(name="UV1", active_render=False, active_clone=False)])
        before = self.catalog.fingerprint(old)
        self.assertIsNotNone(before)
        old.uv_layers[0].active_render, old.uv_layers[1].active_render = False, True
        self.assertNotEqual(before, self.catalog.fingerprint(old))
        self.assertEqual(self.execute(self.operator("expire", key), confirm=True), {"CANCELLED"})
        self.assertIn(old, self.data.meshes)

    def test_scalar_remesh_edit_protects_recovered_mesh(self):
        old, key = self.recoverable(retention_days=0)
        old.remesh_voxel_size = 0.024
        self.assertEqual(self.execute(self.operator("expire", key), confirm=True), {"CANCELLED"})
        self.assertIn(old, self.data.meshes)

    def test_temporary_reference_holds_recovery_proof_across_inventories(self):
        old, key = self.recoverable()
        old.object_users += 1
        self.inventory(12)
        self.assertNotIn(key, self.mirror.catalog.recovery)
        old.object_users -= 1
        self.inventory(13)
        self.assertIn(key, self.mirror.catalog.recovery)
        self.assertEqual(self.execute(self.operator("restore", key)), {"FINISHED"})

    def test_duplicate_mesh_id_or_changed_recovery_proof_blocks_expiry(self):
        old, key = self.recoverable(retention_days=0)
        duplicate = deepcopy(old)
        self.data.meshes.append(duplicate)
        self.assertEqual(self.execute(self.operator("expire", key), confirm=True), {"CANCELLED"})
        self.data.meshes.pop()
        info = json.loads(old[self.catalog.TAG])
        old[self.catalog.TAG] = json.dumps(dict(info, revision="1"))
        self.assertEqual(self.execute(self.operator("expire", key), confirm=True), {"CANCELLED"})
        self.inventory(12, retention_days=0)
        self.assertNotIn(key, self.mirror.catalog.recovery)
        self.assertIn(old, self.data.meshes)

    def test_renamed_texture_keeps_two_scene_users_and_no_retirement_authority(self):
        mesh = self.started()
        mat = self.data.materials.new("Surface")
        image = self.data.images.new("Wallpaper")
        mat.node_tree = NS(nodes=[NS(image=image)])
        self.catalog.mark(self.target, mat, "Materials", "surface-token")
        self.catalog.mark(self.target, image, "Textures", "map-hash")
        mesh.materials.append(mat)
        self.target._get(17).users_scene.append(Native("Other"))
        key = json.loads(image[self.catalog.TAG])["id"]
        image.name_full = "Local edit"
        self.inventory(11)
        folders = json.loads(self.col[self.catalog.INDEX])["folders"]
        self.assertEqual(folders["Textures"][key]["name"], "Local edit")
        self.assertEqual([user[0] for user in folders["Textures"][key]["users"]], [self.scene.name, "Other"])
        self.assertNotIn(key, folders["Recovery"])

    def test_full_return_queue_preserves_prior_epoch_and_pending_mesh(self):
        old = self.started()
        self.mesh(0.25, 2)
        self.session.outgoing.extend(b"x" * 65536)
        with self.assertRaises(ValueError):
            self.inventory(11)
        self.assertEqual(json.loads(self.col[self.sync.INVENTORY])[0], 10)
        self.assertEqual(json.loads(self.col[self.catalog.INDEX])["revision"], "10")
        self.assertEqual(json.loads(old[self.catalog.TAG])["state"], "pending")
        self.assertTrue(old.use_fake_user)
