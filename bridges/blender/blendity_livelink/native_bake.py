# SPDX-License-Identifier: GPL-2.0-or-later
"""Explicit Cycles diffuse bake. The caller owns the resulting packed image."""
from contextlib import ExitStack

import bpy

from .lightmaps import check_uv


def _target(stack, source, image):
    mesh = source.data.copy()
    stack.callback(bpy.data.meshes.remove, mesh)
    target = bpy.data.objects.new("Blendity bake target", mesh)
    stack.callback(bpy.data.objects.remove, target)
    target.matrix_world = source.matrix_world.copy()
    if not source.material_slots:
        mesh.materials.append(None)
    for i, slot in enumerate(target.material_slots):
        original = source.material_slots[i].material if source.material_slots else None
        mat = original.copy() if original else bpy.data.materials.new("Bake diffuse")
        stack.callback(bpy.data.materials.remove, mat)
        slot.material = mat
        mat.use_nodes = True
        nodes = mat.node_tree.nodes
        node = nodes.new("ShaderNodeTexImage")
        node.image = image
        nodes.active = node
    return target


def _render_objects(layer):
    """Flatten ordinary static render contributors, including viewport-hidden lights."""
    if layer.exclude or layer.collection.hide_render:
        return
    if layer.holdout or layer.indirect_only:
        raise ValueError("Bake does not support holdout or indirect-only collections")
    for obj in layer.collection.objects:
        if not obj.hide_render:
            yield obj
    for child in layer.children:
        yield from _render_objects(child)


def _stage(stack, context, obj, size, uv_name):
    check_uv(obj, uv_name)
    if type(size) is not int or not 16 <= size <= 2048:
        raise ValueError("Expected 16 to 2048 pixels")
    if context.view_layer.objects.get(obj.name) != obj or not obj.visible_get() or obj.hide_render:
        raise ValueError("Bake target must be visible in the active view layer")
    contributors = set(_render_objects(context.view_layer.layer_collection))
    if obj not in contributors or context.view_layer.material_override:
        raise ValueError("Render-disabled target or view layer material override")
    scene = bpy.data.scenes.new("Blendity scratch bake")
    stack.callback(bpy.data.scenes.remove, scene)
    scene.render.engine = 'CYCLES'
    scene.cycles.samples = context.scene.cycles.samples
    scene.frame_set(context.scene.frame_current)
    scene.world = context.scene.world
    for other in contributors:
        if other != obj:
            scene.collection.objects.link(other)
    image = bpy.data.images.new("Blendity diffuse lighting", size, size, float_buffer=True)
    try:
        image.colorspace_settings.name = 'Non-Color'
        target = _target(stack, obj, image)
        scene.collection.objects.link(target)
        layer = scene.view_layers[0]
        layer.update()
        layer.objects.active = target
        target.select_set(True, view_layer=layer)
        return image, dict(scene=scene, view_layer=layer, object=target, active_object=target,
                           selected_objects=[target], selected_editable_objects=[target])
    except Exception:
        bpy.data.images.remove(image)
        raise


def _run(context, override, mode, uv_name):
    with context.temp_override(**override):
        return bpy.ops.object.bake(mode, type='DIFFUSE', pass_filter={'DIRECT', 'INDIRECT'},
                                   target='IMAGE_TEXTURES', uv_layer=uv_name, use_clear=True)


def _finish(stack, image, success):
    try:
        stack.close()
        if not success:
            raise RuntimeError("Cycles bake cancelled")
        image.pack()
        image.use_fake_user = True
        return image
    except Exception:
        bpy.data.images.remove(image)
        raise


def bake(context, obj, size=512, uv_name="Blendity UV2"):
    """Blocking entry for isolated background Blender processes only."""
    if not bpy.app.background:
        raise RuntimeError("Use begin() for interactive baking")
    with ExitStack() as stack:
        image, override = _stage(stack, context, obj, size, uv_name)
        try:
            result = _run(context, override, 'EXEC_DEFAULT', uv_name)
        except Exception:
            bpy.data.images.remove(image)
            raise
        return _finish(stack, image, 'FINISHED' in result)


def begin(context, obj, done, size=512, uv_name="Blendity UV2"):
    """Invoke from Blender UI. Cancel using the bake job stop button. done(image, error) runs on main thread.

    Caller rechecks project and revisions before using the detached result.
    """
    if bpy.app.background or bpy.app.is_job_running('OBJECT_BAKE'):
        raise RuntimeError("Interactive Cycles bake unavailable or already running")
    stack = ExitStack()
    image = None
    try:
        image, override = _stage(stack, context, obj, size, uv_name)
        outcome = []

        def complete(target, *_):
            if target == override["object"]:
                outcome.append(True)

        def cancel(target, *_):
            if target == override["object"]:
                outcome.append(False)

        def finalize():
            if bpy.app.is_job_running('OBJECT_BAKE'):
                return 0.1
            try:
                output = _finish(stack, image, outcome == [True])
            except Exception as error:
                done(None, error)
            else:
                done(output, None)
            return None

        for handlers, handler in ((bpy.app.handlers.object_bake_complete, complete),
                                  (bpy.app.handlers.object_bake_cancel, cancel)):
            handlers.append(handler)
            stack.callback(handlers.remove, handler)
        result = _run(context, override, 'INVOKE_DEFAULT', uv_name)
        if 'RUNNING_MODAL' not in result and 'FINISHED' not in result:
            raise RuntimeError("Cycles bake could not start")
        bpy.app.timers.register(finalize, first_interval=0.1)
    except Exception:
        stack.close()
        if image is not None:
            bpy.data.images.remove(image)
        raise
