# SPDX-License-Identifier: GPL-2.0-or-later
"""Hub Blender background fixture. Uses factory data and one temporary .blend."""
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from types import SimpleNamespace
from unittest.mock import patch

import bpy

here = Path(__file__).resolve().parent
sys.path[:0] = [str(here), str(here.parents[2] / "bridges/blender")]
from scene_fixture import MESH, OBJECT, UV0, UV1, deform, revision_header, room_glb
from blendity_livelink import apply


def mesh_names():
    return set(bpy.data.meshes.keys())


def check_room(obj, x):
    mesh = obj.data
    assert tuple(mesh.vertices[0].co) == (x, 0, 0)
    assert [loop.vertex_index for loop in mesh.loops] == [0, 1, 2, 0, 2, 3]
    for name, expected in (("UVMap", UV0), ("Blendity UV2", UV1)):
        assert [tuple(item.vector) for item in mesh.uv_layers[name].uv] == [(u, 1 - v) for u, v in expected]
    assert mesh.uv_layers.active.name == "UVMap"
    assert [p.material_index for p in mesh.polygons] == [0, 1]
    assert [mat["blendity_key"] for mat in mesh.materials] == OBJECT["materials"]


def open_receiver():
    applier = apply.Applier(bpy.context.scene)
    obj = applier.objects[OBJECT["id"]]
    assert obj["artist_note"] == "Keep this"
    assert tuple(obj.users_collection) == (applier.collection,)
    return applier, obj


def check_failed_replacement(applier, obj):
    original = obj.data
    before = mesh_names()
    for packet, binary in ((MESH, room_glb()[:-1]), (MESH, room_glb(failure="uv")),
                           (MESH, room_glb(failure="missing_slot")), deform(float("nan")),
                           (dict(MESH, type="revision126"), room_glb(x=5)),
                           (dict(MESH, revision126=revision_header("preview")), room_glb(x=5)),
                           (dict(MESH, revision126=None), room_glb(x=5))):
        try:
            applier.apply(packet, binary)
        except ValueError:
            pass
        else:
            raise AssertionError("invalid packet was accepted")
        assert obj.data == original and mesh_names() == before
        check_room(obj, 0)

    # The decoder succeeds but writing the Blender mesh fails after allocation.
    def fail_write(me, md):
        me.vertices.add(1)
        raise RuntimeError("fixture write failure")

    with patch.object(apply, "fill_mesh", fail_write):
        try:
            applier.apply(MESH, room_glb(x=5))
        except RuntimeError as error:
            assert str(error) == "fixture write failure"
        else:
            raise AssertionError("failed mesh write was accepted")
    assert obj.data == original and mesh_names() == before
    check_room(obj, 0)


def check_rig_transaction(applier):
    joint = dict(OBJECT, id=900, name="Scene fixture joint", kind="empty")
    packet = dict(MESH, id=901, skin=dict(joints=[joint["id"]]), shapes=["Raise"])
    applier.apply(joint)
    applier.apply(dict(OBJECT, id=packet["id"], name="Rigged scene fixture"))
    applier.apply(packet, room_glb(rig=True))
    obj = applier.objects[packet["id"]]
    mesh = obj.data
    mod = obj.modifiers[apply.SKIN_MODIFIER]
    arm = mod.object
    assert arm.parent == obj and "joint_0" in arm.data.bones and "joint_0" in obj.vertex_groups

    with patch.object(apply.mesh_assets, "_rig", side_effect=AssertionError("hashed animated coordinates")):
        applier.apply(dict(t="weights", id=packet["id"], weights=[.375]))
    assert mesh.shape_keys.key_blocks["Raise"].value == .375

    def state():
        return [set(collection.keys()) for collection in
                (bpy.data.meshes, bpy.data.objects, bpy.data.armatures, bpy.data.shape_keys)]

    def verify():
        assert obj.data == mesh and mod.object == arm and arm.parent == obj
        assert obj["blendity_topology"] == packet["topology"]
        assert mesh.shape_keys.key_blocks["Raise"].value == .375
        assert state() == before

    before = state()
    changed = dict(packet, topology="replacement")
    with patch.object(apply, "bpy", SimpleNamespace(context=SimpleNamespace(mode="EDIT_MESH"))):
        applier.apply(changed, room_glb(rig=True))
        assert packet["id"] in applier.pending_skins
        applier.apply(packet, room_glb(rig=True))
    applier.flush_skins()
    assert not applier.pending_skins
    verify()
    for failure in ("missing_shapes", "missing_joints", "missing_binds", "singular_bind", "invalid_weight", "invalid_joint"):
        try:
            applier.apply(changed, room_glb(rig=True, failure=failure))
        except ValueError:
            verify()
        else:
            raise AssertionError(f"accepted {failure}")

    # Fail after the new candidate's native armature and shape keys exist.
    with patch.object(applier, "_apply_weights", side_effect=RuntimeError("staged weight write failed")):
        try:
            applier.apply(changed, room_glb(rig=True))
        except RuntimeError as error:
            assert str(error) == "staged weight write failed"
            verify()
        else:
            raise AssertionError("failed staged weight write was accepted")

    old_arm = arm.name
    applier.apply(changed, room_glb(rig=True))
    assert old_arm not in bpy.data.objects
    assert obj.modifiers[apply.SKIN_MODIFIER].object.parent == obj
    assert "joint_0" in obj.vertex_groups and obj.data.shape_keys.key_blocks["Raise"].value == .375
    assert obj.data[apply.mesh_assets._RIG] == apply.mesh_assets._rig(obj)


def main():
    bpy.context.preferences.edit.use_global_undo = True
    applier = apply.Applier(bpy.context.scene)
    applier.apply(OBJECT)
    obj = applier.objects[OBJECT["id"]]
    obj["artist_note"] = "Keep this"
    for key in OBJECT["materials"]:
        applier.apply(dict(t="material", key=key, name=f"Room slot {key}"))
    applier.apply(MESH, room_glb())
    check_room(obj, 0)
    check_failed_replacement(applier, obj)

    original = obj.data
    applier.apply(*deform(2))
    assert obj.data == original
    check_room(obj, 2)
    original_name = original.name
    applier.apply(dict(t="material", key=101, name="Renamed sender slot"))
    assert obj.data.materials[0].name == "Renamed sender slot"
    applier.apply(MESH, room_glb())
    assert original_name not in mesh_names()
    check_room(obj, 0)
    assert applier.objects[OBJECT["id"]] == obj
    assert tuple(obj.users_collection) == (applier.collection,)
    assert obj["artist_note"] == "Keep this"
    original_name = obj.data.name

    # A second object owns the same mesh. Incoming topology and position
    # updates and later deletion must leave the local island usable.
    local = bpy.data.objects.new("Local room user", obj.data)
    bpy.context.scene.collection.objects.link(local)
    applier.apply(MESH, room_glb(x=3))
    applier.apply(*deform(4))
    assert local.data == obj.data
    check_room(local, 0)
    applier.apply(dict(t="delete", id=OBJECT["id"]))
    check_room(local, 0)
    applier.apply(OBJECT)
    obj = applier.objects[OBJECT["id"]]
    obj["artist_note"] = "Keep this"
    applier.apply(MESH, room_glb())
    assert local.data.name == original_name
    separate_name = obj.data.name

    # Undo can invalidate all prior RNA handles. Reconnect to a fresh applier.
    bpy.ops.ed.undo_push(message="Before room replacement")
    applier.apply(MESH, room_glb(x=1))
    bpy.ops.ed.undo_push(message="After room replacement")
    assert separate_name not in mesh_names()
    assert bpy.ops.ed.undo() == {"FINISHED"}
    applier, obj = open_receiver()
    check_room(obj, 0)
    old = obj.data.name
    applier.apply(MESH, room_glb(x=1))
    check_room(obj, 1)
    assert old not in mesh_names()

    with TemporaryDirectory(prefix="blendity-1210-") as directory:
        save = str(Path(directory) / "room.blend")
        bpy.ops.wm.save_as_mainfile(filepath=save)
        bpy.ops.wm.open_mainfile(filepath=save)
        applier, obj = open_receiver()
        check_room(obj, 1)
        saved = obj.data
        applier.apply(MESH, room_glb(x=1))
        assert obj.data == saved  # Exact replay adopts the native data.
        applier.apply(MESH, room_glb(x=2))
        check_room(obj, 2)
        retired = obj.data.name
        applier.apply(dict(t="delete", id=OBJECT["id"]))
        assert retired not in mesh_names()
        check_room(bpy.data.objects["Local room user"], 0)

    # An artist's replacement mesh has no matching ownership marker.
    applier.apply(OBJECT)
    obj = applier.objects[OBJECT["id"]]
    local_data = bpy.data.meshes.new("Artist mesh")
    local_data.from_pydata([(0, 0, 0), (0, 0, 1), (0, 1, 0)], [], [(0, 1, 2)])
    obj.data = local_data
    applier.apply(MESH, room_glb())
    assert obj.data == local_data
    applier.apply(dict(t="delete", id=OBJECT["id"]))
    assert "Artist mesh" in mesh_names() and len(local_data.polygons) == 1

    # An artist can link the object itself into another collection. The
    # receiver no longer owns it exclusively and must leave both links intact.
    applier.apply(OBJECT)
    obj = applier.objects[OBJECT["id"]]
    applier.apply(MESH, room_glb())
    mirror = applier.collection
    local_collection = bpy.data.collections.new("Local room collection")
    bpy.context.scene.collection.children.link(local_collection)
    local_collection.objects.link(obj)
    old = obj.data
    applier.apply(MESH, room_glb(x=3))
    applier.apply(dict(t="delete", id=OBJECT["id"]))
    assert set(obj.users_collection) == {mirror, local_collection}
    assert obj.data == old
    check_room(obj, 0)
    # A local material copy inherits custom properties from the sender's
    # material. Reconnect must not mistake those properties for ownership.
    other = dict(OBJECT, id=18, name="Local material override room")
    applier.apply(other)
    obj = applier.objects[other["id"]]
    applier.apply(dict(MESH, id=other["id"]), room_glb())
    local_mat = obj.data.materials[0].copy()
    local_mat.name = "Artist slot copy"
    obj.data.materials[0] = local_mat
    applier = apply.Applier(bpy.context.scene)
    applier.apply(dict(t="material", key=101, name="Renamed sender material after reconnect"))
    assert obj.data.materials[0] == local_mat
    assert local_mat.name == "Artist slot copy"
    check_rig_transaction(applier)
    print("1210 Blender scene bridge passed")


main()
