# SPDX-License-Identifier: GPL-2.0-or-later
"""Paired Blender receiver through the live session dispatcher, without Blender or GPU."""
from importlib import import_module
import json
from pathlib import Path
import sys
from types import SimpleNamespace as NS
import unittest
from unittest.mock import MagicMock, Mock, patch

ROOT = Path(__file__).resolve().parents[3]
with patch.object(sys, "path", [str(ROOT / "tests/artist126/blender"), *sys.path]):
    from scene_fixture import MESH, OBJECT, UV0, UV1, room_glb

PAIR = "p/b/s"
SCOPE = dict(project="p", branch="b", scene="s")
PEER = dict(peer="blender-a", session="socket1")
HELLO = dict(t="ll125", v=1, scene="s", ready=True, **PEER)
SYNC = dict(t="sync126", mode="protect", **SCOPE, **PEER)


class Native(dict):
    # Blender ID equality compares the datablock, independently of custom properties.
    def __eq__(self, other):
        return self is other

    def __ne__(self, other):
        return self is not other

    library = override_library = shape_keys = node_tree = None
    users = 1
    is_editmode = False
    name = name_full = "Room"


def packet(op, rev, body=MESH, component="mesh", asset=""):
    header = dict(type="revision126", object="17", component=component, asset=asset,
                  op=op, revision=str(rev), **SCOPE)
    return dict(body, revision126=header, **PEER)


class BlenderSync(unittest.TestCase):
    def setUp(self):
        self.bpy = bpy = MagicMock()
        bpy.types = NS(Panel=object, AddonPreferences=object, Operator=object, SpaceView3D=MagicMock())
        bpy.app.handlers.persistent = lambda f: f
        bpy.context.mode = "OBJECT"
        self.enterContext(patch.dict(sys.modules, {"bpy": bpy, "mathutils": MagicMock()}))
        self.enterContext(patch.object(sys, "path", [str(ROOT / "bridges/blender"), *sys.path]))
        self.bridge = import_module("blendity_livelink")
        self.sync = self.bridge.sync126
        self.apply = self.sync.apply
        self.mirror = self.sync.Mirror(PAIR)
        self.session = self.bridge._stream.Session(PEER["peer"], {})
        self.collection = Native(blendity_pair126=PAIR)
        self.collection.objects = []
        with patch.object(self.apply.Applier, "_collection", return_value=self.collection):
            self.target = self.apply.Applier(NS(), PAIR)
        self.target._get = self.target.objects.get
        self.target._install_mesh = Mock()
        self.target._lod_materials = Mock()
        self.target.on_object = self.create_object

    def create_object(self, msg, att):
        obj = Native(blendity_id=msg["id"], blendity_kind="mesh")
        obj.type = "MESH"
        obj.hide_viewport, obj.hide_render = False, True
        obj.data = Native()
        obj.data.materials = []
        obj.data.polygons = MagicMock()
        obj.material_slots = []
        obj.modifiers = []
        self.collection.objects.append(obj)
        self.target.objects[msg["id"]] = obj
        self.target.slots[msg["id"]] = msg["materials"]
        self.obj = obj

    def send(self, msg, att=b""):
        self.mirror.dispatch(self.session, self.target, msg, att)

    def start(self, mode="protect"):
        self.send(HELLO)
        self.send(dict(SYNC, mode=mode))
        self.send(dict(t="sync"))
        self.send(OBJECT)
        self.send(dict(t="sync_end"))

    def test_legacy_exact_still_works_without_authorizing_paired_traffic(self):
        legacy = NS(apply=Mock())
        self.session.dispatch(legacy, MESH, b"legacy")
        legacy.apply.assert_called_once_with(MESH, b"legacy")
        self.send(HELLO)
        with self.assertRaises(ValueError):
            self.send(dict(SYNC, project="other"))
        self.send(dict(t="sync"))
        self.send(OBJECT)
        self.assertFalse(self.target.objects)
        offer = self.sync.hello("Blender", PEER["peer"], PAIR)
        self.assertEqual(json.loads(offer)["pair126"], PAIR)
        self.assertLessEqual(len(offer.rstrip()), 511)
        for bad in ("p/b", "p//s", "/".join(["x" * 128] * 3)):
            with self.assertRaises(ValueError):
                self.sync.hello("Blender", PEER["peer"], bad)

    def test_scope_peer_session_and_numeric_owner_must_match(self):
        self.start()
        msg = packet("final", 5)
        for changed in (dict(peer="other"), dict(session="other"), dict(id=18),
                        dict(revision126=dict(msg["revision126"], scene="other"))):
            with self.subTest(changed=changed), self.assertRaises(ValueError):
                self.send(dict(msg, **changed), room_glb())
        self.send(packet("preview", 4), room_glb())
        self.send(dict(HELLO, session="socket2"))
        self.assertIsNone(self.mirror.overlay.route)
        self.send(dict(SYNC, session="socket2"))
        with self.assertRaises(ValueError):
            self.send(msg, room_glb())
        self.target._install_mesh.assert_not_called()

    def test_preview_cancel_and_exact_retry_preserve_corner_uvs_slots_and_owner(self):
        self.start()
        self.send(packet("preview", 1), room_glb())
        self.assertEqual(self.mirror.overlay.route, (17, "mesh"))
        self.send(packet("cancel", 1))
        self.assertIsNone(self.mirror.overlay.route)
        self.send(packet("preview", 2), room_glb())
        for failure in ("missing_slot", "uv", "index"):
            with self.subTest(failure=failure), self.assertRaises(ValueError):
                self.send(packet("final", 2), room_glb(failure=failure))
        self.target._install_mesh.assert_not_called()
        self.send(packet("final", 2), room_glb(slots=(1, 0)))
        self.assertIsNone(self.mirror.overlay.route)
        self.target._install_mesh.assert_called_once()
        obj, mesh, *_ = self.target._install_mesh.call_args.args
        self.assertIs(obj, self.obj)
        self.assertEqual(mesh.uv.tolist(), UV0)
        self.assertEqual(mesh.uv2.tolist(), UV1)
        self.assertEqual(mesh.slots.tolist(), [1, 0])
        with self.assertRaises(ValueError):
            self.send(packet("preview", 1), room_glb())

    def test_oversize_preview_rejected_and_disconnect_releases_handler(self):
        self.start()
        with self.assertRaises(ValueError):
            self.send(packet("preview", 1, dict(MESH, verts=1000001)), room_glb())
        self.send(packet("preview", 1), room_glb())
        self.mirror.close()
        self.bpy.types.SpaceView3D.draw_handler_remove.assert_called_once()
        self.assertIsNone(self.mirror.overlay.data)
        self.target._install_mesh.assert_not_called()

    def test_duplicate_native_ownership_does_not_open_a_writable_session(self):
        self.start()
        self.collection.objects.append(Native(self.obj))
        self.send(dict(HELLO, session="socket2"))
        with self.assertRaises(ValueError):
            self.send(dict(SYNC, session="socket2"))
        self.assertFalse(self.mirror.binding)

    def test_absent_source_is_preserved_and_only_explicit_restore_reopens_owner(self):
        self.start()
        inventory = dict(SYNC, t="inventory126", revision="8", objects=[])
        self.send(inventory)
        self.assertFalse(self.obj.hide_viewport)
        with self.assertRaises(ValueError):
            self.send(inventory)
        self.send(packet("delete", 9, dict(t="delete", id=17, mode="protect"), "root"))
        self.assertTrue(self.obj.hide_viewport)
        self.mirror = self.sync.Mirror(PAIR)
        self.send(HELLO)
        self.send(SYNC)
        with self.assertRaises(ValueError):
            self.send(packet("final", 10), room_glb())
        self.send(packet("restore", 11, dict(t="restore126", id=17, mode="protect"), "root"))
        self.assertFalse(self.obj.hide_viewport)
        self.assertTrue(self.obj.hide_render)
        self.bpy.data.objects.remove.assert_not_called()

    def test_missing_destination_is_protected_and_unlink_survives_reconnect(self):
        self.start()
        self.collection.objects.clear()
        self.target.objects.clear()
        self.mirror.tick(self.target)
        self.assertEqual(self.mirror.missing, {17})
        self.assertFalse(self.mirror.reconnect)
        with self.assertRaises(ValueError):
            self.mirror.resolve(self.target, 17, "delete")
        self.mirror.resolve(self.target, 17, "unlink")
        self.mirror = self.sync.Mirror(PAIR)
        self.start()
        self.assertFalse(self.target.objects)

    def test_automatic_recovery_requests_new_snapshot(self):
        self.start("automatic")
        self.collection.objects.clear()
        self.target.objects.clear()
        self.mirror.tick(self.target)
        self.assertFalse(self.mirror.reconnect)
        self.send(dict(SYNC, t="inventory126", revision="1", objects=["17"], mode="automatic"))
        self.mirror.tick(self.target)
        self.assertTrue(self.mirror.reconnect)
        self.assertFalse(self.session.outgoing)

    def texture(self):
        self.start()
        self.bpy.data.materials.new.side_effect = lambda name: Native()
        self.build = self.enterContext(patch.object(self.apply, "build_material"))
        self.send(dict(t="material", key=101, material126="oak",
                       maps={"Base Map": dict(texture=7, path="sender/path.png")}))
        self.assertFalse(self.target.material_msgs[101]["maps"]["Base Map"]["path"])
        mat = self.obj.data.materials[0]
        self.obj.material_slots = [NS(link="DATA", material=mat)]
        self.assertEqual(mat["material126"], "oak")
        self.image = MagicMock(users=0, size=(1, 1))
        self.image.colorspace_settings.name = "sRGB"
        self.bpy.data.images.get.return_value = self.image
        self.packed = self.enterContext(patch.object(self.apply.texture_files, "packed_png", return_value=self.image))
        body = dict(t="texture", key=7, format="png", width=1, height=1, non_color=False)
        return packet("final", 3, body, "map_3_oak_Base_Map", "material_oak")

    def test_wrong_texture_channel_key_owner_and_local_edits_never_stage_pixels(self):
        msg = self.texture()
        for bad in (dict(msg, key=8), dict(msg, non_color=True),
                    dict(msg, revision126=dict(msg["revision126"], asset="material_ash")),
                    dict(msg, revision126=dict(msg["revision126"], component="map_3_oak_Normal_Map"))):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                self.send(bad, b"png")
        self.target.slots[22] = [101]
        with self.assertRaises(ValueError):
            self.send(msg, b"png")
        del self.target.slots[22]
        self.obj.data.materials[0]["blendity_override"] = True
        with self.assertRaises(ValueError):
            self.send(msg, b"png")
        self.packed.assert_not_called()

    def test_texture_preview_then_failed_shader_rebuild_keeps_original_and_allows_retry(self):
        msg = self.texture()
        mat = self.obj.data.materials[0]
        self.send(dict(msg, revision126=dict(msg["revision126"], op="preview")), b"proxy")
        self.assertFalse(self.target.textures)
        self.assertIs(self.obj.data.materials[0], mat)
        self.assertEqual(self.mirror.overlay.route, (17, "map_3_oak_Base_Map"))
        self.build.side_effect = ValueError("shader failed")
        with self.assertRaisesRegex(ValueError, "shader failed"):
            self.send(msg, b"png")
        self.assertFalse(self.target.textures)
        self.assertIs(self.obj.data.materials[0], mat)
        self.build.side_effect = None
        self.send(msg, b"png")
        self.assertIsNone(self.mirror.overlay.route)
        self.assertIs(self.target.textures[7], self.image)
        self.assertIsNot(self.obj.data.materials[0], mat)
        self.assertIs(self.build.call_args.args[2]["Base Map"], self.image)
        with self.assertRaises(ValueError):
            self.send(msg, b"stale")

    def test_history_change_releases_overlay_before_native_handles_expire(self):
        self.start()
        self.send(packet("preview", 1), room_glb())
        link = self.bridge._Link()
        link.mirror126 = self.mirror
        link.sock = Mock()
        with patch.object(self.bridge, "LINK", link):
            self.bridge._before_history()
        self.assertIsNone(self.mirror.overlay.route)
        self.assertIsNone(link.mirror126)
        self.assertIsNone(link.sock)

    def test_local_uv_edit_blocks_incoming_geometry(self):
        self.start()
        mesh = self.obj.data
        mesh.vertices = MagicMock()
        mesh.loops = MagicMock()
        uv = MagicMock()
        uv.__len__.return_value = 1
        mesh.uv_layers = [NS(name="UVMap", uv=uv)]
        uv.foreach_get.side_effect = lambda key, out: out.fill(0.5)
        mesh["blendity_geometry126"] = self.apply._geometry_stamp(mesh)
        uv.foreach_get.side_effect = lambda key, out: out.fill(0.75)
        with self.assertRaises(ValueError):
            self.send(packet("final", 5), room_glb())
        self.target._install_mesh.assert_not_called()
        self.assertIs(self.obj.data, mesh)

    def test_timer_checks_one_owner_per_tick_and_rotates(self):
        self.start()
        self.send(dict(OBJECT, id=18))
        self.collection.objects.clear()
        self.target.objects.clear()
        self.mirror.tick(self.target)
        self.assertEqual(len(self.mirror.missing), 1)
        self.mirror.tick(self.target)
        self.assertEqual(self.mirror.missing, {17, 18})

    def test_paired_mirror_never_routes_global_animation_kit_or_look_writes(self):
        self.start()
        with patch.object(self.target, "apply") as dispatch:
            for kind in ("clip", "pose", "lod", "lodmesh", "collider", "world", "filters", "render"):
                self.send(dict(t=kind, id=17))
            dispatch.assert_not_called()

    def test_local_override_prevents_unhiding_or_replacing_an_archived_owner(self):
        self.start()
        self.send(packet("delete", 9, dict(t="delete", id=17), "root"))
        self.obj["blendity_override"] = True
        with self.assertRaises(ValueError):
            self.send(packet("restore", 10, dict(t="restore126", id=17), "root"))
        self.assertTrue(self.obj.hide_viewport)

    def test_local_armature_prevents_commit_and_same_revision_can_retry(self):
        self.start()
        self.obj.modifiers = [NS(type="ARMATURE")]
        with self.assertRaises(ValueError):
            self.send(packet("final", 1), room_glb())
        self.obj.modifiers.clear()
        self.send(packet("final", 1), room_glb())
        self.target._install_mesh.assert_called_once()

    def test_only_unused_unmodified_session_material_is_retired(self):
        msg = self.texture()
        mat = self.obj.data.materials[0]
        mat.users = 0
        mat.use_fake_user = False
        self.send(msg, b"png")
        self.bpy.data.materials.remove.assert_called_once_with(mat)
        self.bpy.data.materials.remove.reset_mock()
        current = self.obj.data.materials[0]
        current.users = 0
        current.use_fake_user = True
        self.send(dict(msg, revision126=dict(msg["revision126"], revision="4")), b"png")
        self.bpy.data.materials.remove.assert_not_called()

    def test_parent_update_preserves_archived_or_overridden_child_even_during_hierarchy_swap(self):
        self.start()
        child = self.obj
        self.send(dict(OBJECT, id=18))
        parent = self.obj
        self.target.parents = {17: 18, 18: 17}
        self.target.children = {17: {18}, 18: {17}}
        self.target.active[18] = False
        child.parent = child.matrix_parent_inverse = None
        for flag in ("blendity_override", "blendity_archived126"):
            child[flag] = True
            self.target._parent(17)
            self.target._refresh_visibility(18)
            self.assertIsNone(child.parent)
            self.assertIsNone(child.matrix_parent_inverse)
            self.assertFalse(child.hide_viewport)
            self.assertTrue(parent.hide_viewport)
            del child[flag]
