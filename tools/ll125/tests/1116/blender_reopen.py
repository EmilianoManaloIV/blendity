# SPDX-License-Identifier: GPL-2.0-or-later
"""Hub slot only. Run from factory startup with --python <script> -- write|read <new.blend>."""
from pathlib import Path
import sys

import bpy

here = Path(__file__).resolve().parent
sys.path[:0] = [str(here), str(here.parents[3] / "bridges/blender")]
from test_mesh_assets import fixture, assets
from blendity_livelink.apply import Applier

mode, path, *options = sys.argv[sys.argv.index("--") + 1:]
if options not in ([], ["--all-slots"]):
    raise ValueError(options)
all_slots = bool(options)
msg, att = dict(t="mesh", id=1116, verts=4, topology=1, shapes=["Sender"],
                skin={"joints": [1117]}), fixture()
if mode == "write":
    if Path(path).exists():
        raise FileExistsError(path)
    receiver = Applier(bpy.context.scene)
    obj = bpy.data.objects.new("1116 wall", bpy.data.meshes.new("1116"))
    obj["blendity_id"], obj["blendity_kind"] = 1116, "mesh"
    receiver.collection.objects.link(obj)
    receiver.objects[1116] = obj
    receiver.apply(msg, att)
    me = obj.data
    obj.shape_key_add(name="Local").data[0].co.z = .125
    rig = bpy.data.objects.new("1116 rig", bpy.data.armatures.new("1116 rig"))
    bpy.context.scene.collection.objects.link(rig)
    obj.modifiers.new("Local", "ARMATURE").object = rig
    # The two faces use slots 2 and 3. Keep slot 0 as an independent local edit.
    names = ("Local", "Unused", "Wall", "Ceiling") if all_slots else ("Local",)
    for name in names:
        me.materials.append(bpy.data.materials.new(name))
    bpy.context.scene.collection.objects.link(bpy.data.objects.new("1116 instance", me))
    bpy.ops.wm.save_as_mainfile(filepath=path)
elif mode == "read":
    bpy.ops.wm.open_mainfile(filepath=path)
    obj = bpy.data.objects["1116 wall"]
    me = obj.data
    receiver = Applier(bpy.context.scene)
    assert receiver.objects[1116] == obj
    receiver.apply(msg, att)
    receiver._assign_materials(1116)
    assert obj.data == me
    assert bpy.data.objects["1116 instance"].data == me
    assert me.shape_keys.key_blocks["Local"].data[0].co.z == .125
    assert obj.modifiers["Local"].object == bpy.data.objects["1116 rig"]
    assert me.materials[0].name == "Local"
    if all_slots:
        assert [face.material_index for face in me.polygons] == [2, 3]
        assert [me.materials[f.material_index].name for f in me.polygons] == ["Wall", "Ceiling"]
    assert me.uv_layers.active.name == "UVMap"
    assert [tuple(v.vector) for v in me.uv_layers[assets.UV2_NAME].uv] == [
        (.25, .25), (.25, .75), (.75, .25), (.75, .25), (.25, .75), (.875, .25)]
else:
    raise ValueError(mode)
print("1116 passed", mode)
