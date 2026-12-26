# SPDX-License-Identifier: GPL-2.0-or-later
"""Hub slot only. Run with factory startup and -- create PATH or -- reopen PATH.
Interactive cancellation: run in fresh UI with -- cancel and use the job stop button during bake.
"""
from pathlib import Path
import sys
import struct

import bpy

here = Path(__file__).resolve()
sys.path.insert(0, str(here.parents[4] / "bridges/blender"))
sys.path.insert(0, str(here.parent))
from blendity_livelink import lightmaps, native_bake
from test_decode import PAGE, BINDING


def snapshot(obj):
    mat = obj.material_slots[0].material
    return (tuple(o.name for o in bpy.context.selected_objects), bpy.context.active_object.name,
            obj.data.uv_layers.active.name, tuple(s.material.name for s in obj.material_slots),
            tuple((n.name, n.type) for n in mat.node_tree.nodes),
            tuple((l.from_node.name, l.to_node.name) for l in mat.node_tree.links),
            mat.node_tree.nodes.active, tuple(len(getattr(bpy.data, name)) for name in
                                              ("objects", "meshes", "materials", "scenes")))


def check_images():
    tree = bpy.data.materials["1119 preview"].node_tree
    surf = next(n for n in tree.nodes if n.type == 'OUTPUT_MATERIAL').inputs["Surface"]
    emission = surf.links[0].from_node
    assert emission.type == 'EMISSION'
    tex = emission.inputs["Color"].links[0].from_node
    assert tex.type == 'TEX_IMAGE'
    mapping = tex.inputs["Vector"].links[0].from_node
    assert mapping.type == 'MAPPING'
    assert tuple(mapping.inputs["Scale"].default_value) == (0.5, 0.75, 1)
    assert tuple(mapping.inputs["Location"].default_value) == (0.25, 0.125, 0)
    uv = mapping.inputs["Vector"].links[0].from_node
    assert uv.type == 'UVMAP' and uv.uv_map == "Blendity UV2"
    assert tex.image.packed_file and tex.image.is_float
    assert list(tex.image.pixels) == [2, 0, 0, 1, 0, 1, 0, 1]
    native = bpy.data.images["1119 native"]
    assert native.packed_file and native.is_float and max(list(native.pixels)[::4]) > 0


def run(args):
    if args[0] == "reopen":
        bpy.ops.wm.open_mainfile(filepath=args[1])
        check_images()
        print("1119 reopen OK")
        return
    assert args[0] in ("create", "cancel") and not bpy.data.filepath
    ctx = bpy.context
    obj = ctx.active_object
    assert obj.name == "Cube" and obj.data.uv_layers.active
    mat = bpy.data.materials.new("1119 source")
    mat.use_nodes = True
    obj.data.materials.clear()
    obj.data.materials.append(mat)
    obj.data.uv_layers.new(name="Blendity UV2", do_init=True)
    obj.data.uv_layers.active_index = 0
    disabled = bpy.data.collections.new("Disabled for render")
    ctx.scene.collection.children.link(disabled)
    disabled.hide_render = True
    light = bpy.data.lights.new("Disabled", 'POINT')
    light.energy = 100000
    hidden = bpy.data.objects.new("Disabled", light)
    disabled.objects.link(hidden)
    ctx.scene.objects["Light"].hide_set(True)
    ctx.view_layer.update()
    contributors = set(native_bake._render_objects(ctx.view_layer.layer_collection))
    assert hidden not in contributors and ctx.scene.objects["Light"] in contributors
    before = snapshot(obj)
    images = len(bpy.data.images)
    if args[0] == "cancel":
        def done(image, error):
            assert image is None and "cancelled" in str(error)
            assert snapshot(obj) == before and len(bpy.data.images) == images
            print("1119 cancel OK")
        ctx.scene.cycles.samples = 1024
        native_bake.begin(ctx, obj, done, size=1024)
        return
    ctx.scene.cycles.samples = 2
    original = native_bake._run
    try:
        native_bake._run = lambda *_: {'CANCELLED'}
        try:
            native_bake.bake(ctx, obj, 32)
            raise AssertionError("Cancelled bake published")
        except RuntimeError as error:
            assert "cancelled" in str(error)
    finally:
        native_bake._run = original
    assert snapshot(obj) == before and len(bpy.data.images) == images
    native = native_bake.bake(ctx, obj, 64)
    assert snapshot(obj) == before
    native.name = "1119 native"
    binding = BINDING[:40] + struct.pack("<4f", 0.5, 0.75, 0.25, 0.125)
    preview = lightmaps.preview_material(obj, lightmaps.decode(PAGE, binding, binding))
    preview.name = "1119 preview"
    preview.use_fake_user = True
    check_images()
    assert not Path(args[1]).exists()
    bpy.ops.wm.save_as_mainfile(filepath=args[1])
    print("1119 create OK")


run(sys.argv[sys.argv.index("--") + 1:])
