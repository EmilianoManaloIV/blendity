# SPDX-License-Identifier: GPL-2.0-or-later
"""Hub only: blender -b --factory-startup --python-exit-code 1 --python tools/ll125/tests/1118/background.py"""
import math
import sys
import tempfile
from pathlib import Path
from types import SimpleNamespace

import bpy

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_photometry import HDRI, PROBE, ROW, message, p

assert bpy.app.background and not bpy.data.filepath
scene = bpy.context.scene
light = bpy.data.lights.new("1118", "POINT")
obj = bpy.data.objects.new("1118", light)
scene.collection.objects.link(obj)
obj.scale = (2, 4, 1)
obj.rotation_euler.z = math.pi/3

p.mark_light(obj)
link = SimpleNamespace(scene=scene, _get=lambda oid: obj)
world = scene.world = bpy.data.worlds.new("1118")
world.use_nodes = True
nodes = world.node_tree.nodes
env = nodes.new("ShaderNodeTexEnvironment")
env.name = "BL Environment"
env.image = bpy.data.images.new("1118", 8, 4, float_buffer=True)
env.image.pixels[:4] = (4, 1, 0, 1)
env.image.pack()
mapping = nodes.new("ShaderNodeMapping")
mapping.name = "BL Mapping"
background = next(n for n in nodes if n.type == "BACKGROUND")
background.name = "BL Background"
coords = nodes.new("ShaderNodeTexCoord")
world.node_tree.links.new(coords.outputs["Generated"], mapping.inputs["Vector"])
world.node_tree.links.new(mapping.outputs["Vector"], env.inputs["Vector"])
world.node_tree.links.new(env.outputs[0], background.inputs["Color"])
p.mark_world(world, 42)
for engine in ("CYCLES", "BLENDER_EEVEE"):
    scene.render.engine = engine
    p.reset125(link)
    for kind, unit in enumerate((1, 2, 2, 4, 4)):
        row = dict(ROW, kind=kind, assumed_unit=unit)
        p.receive(link, message(dict(type="lights", lights=[row]), kind+1), b"")
        assert "assumed" in link.status125, link.status125
    assert obj.data.shape == "ELLIPSE"
    assert math.isclose(obj.data.size, 2, rel_tol=1e-5)
    assert math.isclose(obj.data.size_y, 0.5, rel_tol=1e-5)
    assert math.isclose(obj.data.energy, 200*math.pi**2/683, rel_tol=1e-5)
    p.receive(link, message(HDRI), b"")
    assert "rotation" in link.status125, link.status125
    assert math.isclose(mapping.inputs["Rotation"].default_value.z, -math.pi/2, rel_tol=1e-5)
    p.receive(link, message(PROBE), b"")
    assert "metadata only" in link.status125
obj.data.energy = 99
with tempfile.TemporaryDirectory() as folder:
    filename = str(Path(folder) / "1118.blend")
    bpy.ops.wm.save_as_mainfile(filepath=filename)
    bpy.ops.wm.open_mainfile(filepath=filename)
    obj = bpy.data.objects["1118"]
    assert "metadata only" in obj["blendity_probe_irradiance"]
    link.scene = bpy.context.scene
    p.reset125(link)
    p.receive(link, message(dict(type="lights", lights=[])), b"")
    assert "preserved" in link.status125 and obj.data.energy == 99
print("1118 RNA conversion and reopen passed")
