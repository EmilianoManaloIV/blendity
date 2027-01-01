# SPDX-License-Identifier: GPL-2.0-or-later
"""Render disposable Blender inspection frames on CPU."""
from pathlib import Path
import bpy
from mathutils import Vector


def view(root, host, name):
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 4
    scene.render.resolution_x = 360
    scene.render.resolution_y = 360
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.view_settings.view_transform = "Standard"
    scene.render.filepath = str(Path(root) / (name + ".png"))
    mesh = host.data
    points = [host.matrix_world @ vertex.co for vertex in mesh.vertices]
    center = sum(points, Vector()) / len(points)
    normal = (host.matrix_world.to_3x3().inverted().transposed() @ mesh.polygons[0].normal).normalized()
    camera = scene.camera
    if camera is None:
        bpy.ops.object.camera_add()
        scene.camera = bpy.context.object
        camera = scene.camera
    camera.location = center + normal * 5
    camera.rotation_euler = (-normal).to_track_quat("-Z", "Y").to_euler()
    camera.data.type = "ORTHO"
    camera.data.ortho_scale = max((v - center).length for v in points) * 2.2
    lamp = bpy.data.objects.get("Decal inspection sun")
    if not lamp:
        light = bpy.data.lights.new("Decal inspection sun", "SUN")
        light.energy = 3
        lamp = bpy.data.objects.new("Decal inspection sun", light)
        scene.collection.objects.link(lamp)
    lamp.rotation_euler = camera.rotation_euler
    for obj in scene.objects:
        if obj.name in ("Cube", "Light") and obj != host and obj.users_collection[0].name == "Collection":
            obj.hide_render = True
    bpy.ops.render.render(write_still=True)
