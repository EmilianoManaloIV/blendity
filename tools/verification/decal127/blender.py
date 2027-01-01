# SPDX-License-Identifier: GPL-2.0-or-later
"""Run with Blender in a disposable factory-startup scene."""
import json
from pathlib import Path
import sys

import bpy

root = Path(__file__).resolve().parent
sys.path.insert(0, str(root))
from initial_sync_native import link, send


def replay(client, name):
    with (root / name).open("rb") as wire:
        while line := wire.readline():
            frame = json.loads(line)
            send(client, frame, wire.read(frame.get("bin", 0)))


def inspect(obj, overlay, side, moved=False):
    assert len(obj.data.polygons) == 4
    assert len(obj.data.uv_layers) == (1 if overlay else 2)
    assert len(obj.data.uv_layers[0].data) == 12
    assert len(obj.data.materials) == 1
    material = obj.data.materials[0]
    assert material.surface_render_method == ("BLENDED" if overlay else "DITHERED")
    image = next(node.image for node in material.node_tree.nodes if node.type == "TEX_IMAGE")
    assert image.packed_file and tuple(image.size) == (side, side)
    pixels = image.pixels[:]
    def pixel(x, y):
        at = 4 * (x + side * (side - 1 - y))
        return pixels[at:at + 4]
    if side == 16:
        assert pixel(12 if moved else 3, 4)[0] > .7
        assert pixel(3 if moved else 12, 4)[0] < .2 if not overlay else pixel(12, 4)[3] == 0
        assert abs(pixel(7, 6)[3] - (.5 if overlay else 1)) < .01
    else:
        assert pixel(3, 4)[0] < .2 and pixel(3, 4)[3] == 1
    if overlay:
        shader = next(n for n in material.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
        assert shader.inputs["Alpha"].is_linked
    print("PASS", obj.name, side, material.surface_render_method, len(obj.data.polygons), flush=True)


client = link()
replay(client, "place.bin")
objects = client.applier.objects
inspect(objects[1], True, 16)
inspect(objects[2], False, 16)
inspect(objects[3], False, 8)
start = objects[1].data.vertices[0].co.copy()
replay(client, "move.bin")
assert abs((objects[1].data.vertices[0].co - start).length - .25) < .001
inspect(objects[2], False, 16, True)
inspect(objects[3], False, 8)
replay(client, "remove.bin")
assert 1 not in objects
inspect(objects[2], False, 8)
inspect(objects[3], False, 8)
names = [objects[k].name for k in (2, 3)]
filename = str(root / "Decal.blend")
bpy.ops.wm.save_as_mainfile(filepath=filename)
bpy.ops.wm.open_mainfile(filepath=filename)
for name in names:
    inspect(bpy.data.objects[name], False, 8)
print("PASS Blender decals", flush=True)
