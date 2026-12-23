# SPDX-License-Identifier: GPL-2.0-or-later
"""Hub only. Run with --background --factory-startup --python-exit-code 1 --python <file>."""
from pathlib import Path
import sys
import tempfile

import bpy

sys.path.insert(0, str(Path(__file__).resolve().parents[4] / "bridges/blender/blendity_livelink"))
import surfaces as s

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
bpy.ops.mesh.primitive_plane_add()
obj = bpy.context.object
original = bpy.data.materials.new("Hand edited")
if original.node_tree is None:
    original.use_nodes = True
mark = original.node_tree.nodes.new("ShaderNodeValue")
mark.outputs[0].default_value = .375
obj.data.materials.append(original)
shared = obj.copy()
scene.collection.objects.link(shared)
shared.hide_render = True
packed = bpy.data.images.new("Packed", 2, 2, alpha=True)
packed.colorspace_settings.name = "Non-Color"
packed.alpha_mode = "CHANNEL_PACKED"
packed.pixels[:] = [.5, .25, 1, .75] * 4
uv = obj.data.uv_layers[0].name
maps = dict(Metallic=dict(component=2), Roughness=dict(component=1), Normal=dict(flip_green=True),
            DetailMask=dict(component=3), Height={}, DetailNormal={}, Opacity={})
spec = dict(version=1, alpha="Mask", maps=maps, height_metres=-.2,
            constants=dict(DetailColor=[128, 128, 255, 255]))
for model in ("principled", "toon"):
    mat, notes = s.build_material(dict(spec, model=model), dict.fromkeys(maps, packed), [uv])
    nodes = mat.node_tree.nodes
    shader = next(n for n in nodes if n.type == "BSDF_PRINCIPLED")
    assert shader.inputs["Metallic"].links[0].from_socket.name == "Blue"
    assert shader.inputs["Roughness"].links[0].from_socket.name == "Green"
    assert any(n.label == "DIFFERENCE" for n in nodes)
    assert any(n.label == "LESS_THAN" for n in nodes)
    assert any(n.type == "DISPLACEMENT" and abs(n.inputs["Scale"].default_value + .2) < 1e-6 for n in nodes)
    assert any(link.from_socket.name == "Alpha" and link.from_node.label == "DetailMask"
               for link in mat.node_tree.links)
    assert notes
    bpy.data.materials.remove(mat)

bpy.ops.object.camera_add(location=(0, 0, 3))
scene.camera = bpy.context.object
scene.camera.data.type = "ORTHO"
scene.camera.data.ortho_scale = 2.5
scene.render.resolution_x = scene.render.resolution_y = 64
scene.render.resolution_percentage = 100
scene.render.image_settings.file_format = "OPEN_EXR"
tile = dict(version=1, model="unlit", constants=dict(BaseColor=[128, 64, 255, 255]))
mat, notes = s.build_material(tile, {}, [])
expected = s._constants(tile)["BaseColor"][:3]
samples = []
with tempfile.TemporaryDirectory() as folder, s.preview(obj, 0, mat):
    assert obj.material_slots[0].material == mat and shared.material_slots[0].material == original
    engines = ("CYCLES",) if "--cpu-only" in sys.argv else ("BLENDER_EEVEE", "CYCLES")
    for engine in engines:
        scene.render.engine = engine
        if engine == "CYCLES":
            scene.cycles.device = "CPU"
            scene.cycles.samples = 4
            scene.cycles.use_denoising = False
        scene.render.filepath = str(Path(folder) / (engine + ".exr"))
        bpy.ops.render.render(write_still=True)
        image = bpy.data.images.load(scene.render.filepath)
        start = 4 * (32 * 64 + 32)
        rgb = tuple(image.pixels[start:start + 3])
        bpy.data.images.remove(image)
        print(engine, rgb, "expected", expected)
        assert max(abs(a-b) for a, b in zip(rgb, expected)) < .005
        samples.append(rgb)
if len(samples) == 2:
    assert max(abs(a-b) for a, b in zip(*samples)) < .005
assert obj.material_slots[0].link == "DATA" and obj.material_slots[0].material == original
assert mark.outputs[0].default_value == .375 and mat.users == 0
print("1117 tile and restoration passed")
