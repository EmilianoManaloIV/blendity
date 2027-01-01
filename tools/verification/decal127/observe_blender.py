# SPDX-License-Identifier: GPL-2.0-or-later
"""Inspect a full, unpaired Blendity replay in a disposable Blender process."""
import os
import hashlib
import json
from pathlib import Path
import sys
from array import array

import bpy

root = Path(__file__).resolve().parent
sys.path.insert(0, str(root))
from initial_sync_native import link, send
from blender_view import view

def render(host, name):
    if os.environ.get("BLENDITY_DECAL_HEADLESS") != "1":
        view(root, host, name)

meta = json.loads((root / "capture.json").read_text(encoding="utf8"))
client = link()


def replay(filename):
    with (root / filename).open("rb") as stream:
        while line := stream.readline():
            header = json.loads(line)
            send(client, header, stream.read(header.get("bin", 0)))
    bpy.context.view_layer.update()


def signature(obj, overlay):
    mesh = obj.data
    assert len(mesh.polygons) and mesh.uv_layers
    material = mesh.materials[0]
    assert material.surface_render_method == ("BLENDED" if overlay else "DITHERED")
    images = [n.image for n in material.node_tree.nodes if n.type == "TEX_IMAGE" and n.image]
    assert images
    image = images[0]
    pixels = array("f", [0]) * len(image.pixels)
    image.pixels.foreach_get(pixels)
    if overlay:
        assert min(pixels[3::4]) < .01 and max(pixels[3::4]) > .99
        assert any(.45 < a < .55 for a in pixels[3::4])
    points = [obj.matrix_world @ v.co for v in mesh.vertices]
    center = tuple(round(sum(v[i] for v in points) / len(points), 5) for i in range(3))
    digest = hashlib.sha256(pixels.tobytes()).hexdigest()
    print("Observed", obj.name, center, len(mesh.polygons), tuple(image.size), digest, flush=True)
    return center, digest


def check_restored(obj):
    expected = meta.get("restored")
    if not expected:
        return
    material = obj.data.materials[0]
    assert material.surface_render_method == "DITHERED"
    shader = next(n for n in material.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    inputs = shader.inputs
    assert not any(inputs[key].is_linked for key in ("Metallic", "Roughness"))
    textured = "rgba" in expected
    assert inputs["Base Color"].is_linked == textured and inputs["Alpha"].is_linked == textured
    if textured:
        image = next(n.image for n in material.node_tree.nodes if n.type == "TEX_IMAGE" and n.image)
        assert tuple(image.size) == (expected["side"],) * 2
        # The packed byte image exposes normalized sRGB values.
        assert not image.is_float and image.colorspace_settings.name == "sRGB"
        rgba = [v / 255 for v in expected["rgba"]]
        pixels = image.pixels[:]
        assert all(abs(v - rgba[i % 4]) < .001 for i, v in enumerate(pixels))
        print("PASS restored host pixels", len(pixels) // 4, expected["rgba"], flush=True)
    color = list(inputs["Base Color"].default_value[:3]) + [inputs["Alpha"].default_value]
    assert all(abs(a - b) < 1e-5 for a, b in zip(color, expected["color"]))
    assert abs(inputs["Metallic"].default_value - expected["metallic"]) < 1e-5
    assert abs(inputs["Roughness"].default_value - expected["roughness"]) < 1e-5
    print("PASS restored host material", material.name, color, flush=True)


replay("place.bin")
objects = client.applier.objects
assert len(objects) == 3 and all(obj.data.polygons for obj in objects.values())
overlay = meta["overlay"]
host = meta["host"]
first = signature(objects[overlay], True)
surface = signature(objects[host], False)
render(objects[host], "placed")
if "Wall" in [obj.name for obj in objects.values()]: render(bpy.data.objects["Wall"], "placed-overlay")
replay("move.bin")
second = signature(objects[overlay], True)
moved = signature(objects[host], False)
render(objects[host], "moved")
if "Wall" in [obj.name for obj in objects.values()]: render(bpy.data.objects["Wall"], "moved-overlay")
assert second[0] != first[0] and moved[1] != surface[1]
replay("remove.bin")
assert overlay not in objects and host in objects and len(objects) == 2
check_restored(objects[host])
render(objects[host], "removed")
if "Wall" in [obj.name for obj in objects.values()]: render(bpy.data.objects["Wall"], "removed-overlay")
name = objects[host].name
filename = str(root / "reopened.blend")
bpy.ops.wm.save_as_mainfile(filepath=filename)
bpy.ops.wm.open_mainfile(filepath=filename)
assert bpy.data.objects[name].data.polygons
check_restored(bpy.data.objects[name])
print("PASS Blender decals", flush=True)
