# SPDX-License-Identifier: GPL-2.0-or-later
"""Capture one staged eye in a dedicated, factory-started Blender process."""

from array import array
from contextlib import contextmanager
from hashlib import sha256
import json
import math
from pathlib import Path
import sys
from tempfile import TemporaryDirectory

from . import look


def _mist(scene, layer, tree, mist):
    settings = scene.world.mist_settings
    settings.falloff = "LINEAR"
    if hasattr(settings, "intensity"):
        settings.intensity = 0
    look.setting(settings, "start", mist["start"])
    look.setting(settings, "depth", mist["depth"])
    layer.use_pass_mist = True
    scene.compositing_node_group = tree
    scene.render.use_compositing = True
    tree.interface.new_socket(name="Image", in_out="OUTPUT", socket_type="NodeSocketColor")
    output = tree.nodes.new("NodeGroupOutput")
    source = tree.nodes.new("CompositorNodeRLayers")
    source.scene = scene
    source.layer = layer.name
    mix = tree.nodes.new("ShaderNodeMix")
    mix.data_type = "RGBA"
    mix.blend_type = "MIX"
    mix.clamp_result = False
    # Mix has duplicate sockets for scalar, vector and colour data types.
    a, b = [s for s in mix.inputs if s.type == "RGBA"]
    b.default_value = (*mist["color"], 1)
    tree.links.new(source.outputs["Mist"], mix.inputs[0])
    tree.links.new(source.outputs["Image"], a)
    tree.links.new(next(s for s in mix.outputs if s.type == "RGBA"), output.inputs[0])
    values = [settings.start, settings.depth, *b.default_value[:3]]
    return "composite.mist-linear:" + ",".join(format(v, ".9g") for v in values)


@contextmanager
def _stage(bpy, scene, camera, q):
    if scene != bpy.context.scene or camera.type != "CAMERA" or scene.objects.get(camera.name) != camera:
        raise ValueError("Select an eye camera in the active staged scene")
    if scene.frame_current != q["frame"] or scene.frame_subframe or scene.unit_settings.scale_length != 1:
        raise ValueError("Stage the requested whole frame at metre scale before capturing")
    pose = camera.evaluated_get(bpy.context.evaluated_depsgraph_get()).matrix_world.copy()
    if not all(math.isfinite(v) for row in pose for v in row):
        raise ValueError("Invalid evaluated camera pose")
    data = bpy.data
    temp = scene.copy()
    obj = lens = world = tree = None
    try:
        temp.animation_data_clear()
        temp.timeline_markers.clear()
        temp.compositing_node_group = None
        lens = data.cameras.new("Comparison")
        obj = data.objects.new("Comparison", lens)
        temp.collection.objects.link(obj)
        obj.matrix_world = pose
        temp.camera = obj
        look.configure(temp, lens, q)
        layer = temp.view_layers[bpy.context.view_layer.name]
        for item in temp.view_layers:
            item.use = item == layer
        layer.use_pass_combined = True
        layer.samples = 0
        if temp.render.engine == "CYCLES":
            layer.cycles.use_denoising = False
        local_world = getattr(layer, "world_override", None) or scene.world
        if "world" in q or not local_world:
            world = data.worlds.new("Comparison")
            world.use_nodes = True
            background = next(n for n in world.node_tree.nodes if n.type == "BACKGROUND")
            background.inputs["Color"].default_value = (*q.get("world", [0, 0, 0]), 1)
            background.inputs["Strength"].default_value = 1
        elif "mist" in q:
            world = local_world.copy()
            world.animation_data_clear()
        if world:
            if getattr(layer, "world_override", None):
                layer.world_override = None
            temp.world = world
        filters = []
        if "mist" in q:
            tree = data.node_groups.new("Comparison", "CompositorNodeTree")
            filters.append(_mist(temp, layer, tree, q["mist"]))
        yield temp, filters, [list(row) for row in pose]
    finally:
        data.scenes.remove(temp)
        if tree:
            data.node_groups.remove(tree)
        if obj:
            data.objects.remove(obj, do_unlink=True)
        if lens:
            data.cameras.remove(lens)
        if world:
            data.worlds.remove(world)


def _rgb(pixels, q, linear):
    """Blender's image buffer starts at bottom left. Keep HDR and negative values."""
    x, y, w, h = q["crop"]
    width, height = q["width"], q["height"]
    if len(pixels) != 4 * width * height:
        raise ValueError("Incomplete RGBA image")
    rgb = array("f")
    for row in range(height - y - 1, height - y - h - 1, -1):
        start = (row * width + x) * 4
        rgba = pixels[start:start + 4 * w]
        if any(alpha != 1 for alpha in rgba[3::4]):
            raise ValueError("Expected opaque comparison frame")
        packed = array("f", [0]) * (w * 3)
        for channel in range(3):
            packed[channel::3] = rgba[channel::4]
        rgb.extend(packed)
    if not all(map(math.isfinite, rgb)):
        raise ValueError("Nonfinite pixel")
    if not linear:
        return bytes(round(v * 255) for v in rgb)
    if sys.byteorder != "little":
        rgb.byteswap()
    return rgb.tobytes()


def _read(bpy, path, q, linear):
    image = bpy.data.images.load(str(path), check_existing=False)
    try:
        if tuple(image.size) != (q["width"], q["height"]) or image.is_float != linear:
            raise ValueError("Unexpected image dimensions or precision")
        if linear and image.colorspace_settings.name != "Linear Rec.709":
            raise ValueError("Use the default Blender linear Rec.709 colour configuration")
        if not linear:
            image.colorspace_settings.name = "Non-Color"  # Read encoded PNG bytes without decoding sRGB.
        pixels = array("f", [0]) * (4 * q["width"] * q["height"])
        image.pixels.foreach_get(pixels)
        return _rgb(pixels, q, linear)
    finally:
        bpy.data.images.remove(image)


def _metadata(bpy, scene, q, filters):
    lens = scene.camera.data
    r = scene.render
    cycles = r.engine == "CYCLES"
    samples = scene.cycles.samples if cycles else scene.eevee.taa_render_samples
    result = {k: q[k] for k in (*look.IDS, "time_us", "eye", "crop")}
    result.update(version=1, profile=next(k for k, v in look.ENGINES.items() if v == r.engine),
                  build="Blender-" + ".".join(map(str, bpy.app.version)),
                  frame=scene.frame_current, width=r.resolution_x, height=r.resolution_y,
                  seed=scene.cycles.seed if cycles else 0, quality=f"samples-{samples}",
                  jitter="cycles-fixed" if cycles else "eevee-taa", denoise="off",
                  projection="Perspective" if lens.type == "PERSP" else "Orthographic",
                  near_m=lens.clip_start, far_m=lens.clip_end,
                  lens=lens.lens if lens.type == "PERSP" else lens.ortho_scale,
                  sensor_mm=lens.sensor_width if lens.type == "PERSP" else 0,
                  pixel_aspect=r.pixel_aspect_x / r.pixel_aspect_y,
                  shift_x=lens.shift_x, shift_y=lens.shift_y,
                  exposure_ev=scene.view_settings.exposure, filters=filters)
    return result


def _render(bpy, scene, q, filters, folder):
    r = scene.render
    r.filepath = str(folder / "frame.exr")
    fmt = r.image_settings
    fmt.file_format = "OPEN_EXR"
    fmt.color_depth = "32"
    fmt.color_mode = "RGBA"
    fmt.exr_codec = "ZIP"
    fmt.color_management = "FOLLOW_SCENE"
    if bpy.ops.render.render(scene=scene.name, write_still=True) != {"FINISHED"}:
        raise RuntimeError("Comparison render cancelled")
    linear = _read(bpy, folder / "frame.exr", q, True)
    fmt.file_format = "PNG"
    fmt.color_depth = "8"
    fmt.color_mode = "RGBA"
    png = folder / "frame.png"
    results = [image for image in bpy.data.images if image.type == "RENDER_RESULT"]
    if len(results) != 1:
        raise RuntimeError("Missing or ambiguous render result")
    results[0].save_render(str(png), scene=scene)
    display = _read(bpy, png, q, False)
    common = _metadata(bpy, scene, q, filters)
    result = {}
    for output, payload, space, view in (
        ("Linear", linear, "Rec709", "identity"),
        ("Display", display, "sRGB", scene.view_settings.view_transform.lower()),
    ):
        file = folder / f"destination.{output}.rgb"
        file.write_bytes(payload)
        digest = sha256(payload).hexdigest()
        if sha256(file.read_bytes()).hexdigest() != digest:
            raise IOError("Incomplete comparison output")
        result[output] = dict(common, output=output, image=digest, color_space=space, view=view)
    return result


def capture(scene, camera, request, directory):
    """Caller verifies scene, hardware, pose and shared clock at the staged frame."""
    look.validate(request)
    target = Path(directory).absolute()
    if target.exists():
        raise FileExistsError(target)
    import bpy
    if not bpy.app.background or bpy.app.version < (5, 2, 0):
        raise RuntimeError("Capture in an isolated Blender 5.2+ background process")
    with TemporaryDirectory(dir=target.parent) as scratch:
        folder = Path(scratch)
        with _stage(bpy, scene, camera, request) as (temp, filters, pose):
            result = _render(bpy, temp, request, filters, folder)
        evidence = folder / "evidence"
        evidence.mkdir()
        for file in folder.iterdir():
            if file.is_file():
                file.rename(evidence / file.name)
        # 1089 and 1132 spell the same scene-linear primaries differently.
        frames = dict(result, Linear=dict(result["Linear"], color_space="linear-sRGB"))
        for name, record in (("destination", result), ("settings", dict(request=request, matrix=pose)),
                             ("compare", dict(has_depth=False, frames=frames))):
            (evidence / (name + ".json")).write_text(
                json.dumps(record, allow_nan=False, indent=2), encoding="utf-8")
        evidence.rename(target)
    return result


def capture_receiver(applier, camera, request, directory, *, surfaces=(), atlases=(), volume=None):
    """Explicit background capture of a bound receiver, with temporary object slots.

    surfaces contains (object ID, slot) pairs. atlases contains (object ID, slot,
    decoded Preview) triples from independently verified bindings. volume is an
    optional (group ID, trusted bindings) pair. Never called from the socket.
    """
    from contextlib import ExitStack
    import bpy
    from . import lightmaps, surfaces as materials, volume_preview

    if (not bpy.app.background or bpy.context.mode != "OBJECT" or applier.scene != bpy.context.scene
            or not applier.binding or applier.binding.get("scene") != request["scene"]):
        raise ValueError("Stage the matching receiver scene in background Object Mode")
    warnings = []
    if volume is not None:
        report = volume_preview.inspect_group(applier.scene, *volume)
        if not report.boundaries:
            raise ValueError("Unavailable volume group")
        warnings.extend(report.warnings)
        request = dict(request, exposure_ev=request["exposure_ev"] + report.exposure_ev)

    occupied = set()

    def reserve(oid, slot):
        obj = applier._get(oid)
        if obj is None or obj.type != "MESH" or (oid, slot) in occupied:
            raise ValueError("Missing or conflicting capture target")
        occupied.add((oid, slot))
        return obj

    with ExitStack() as stack:
        for oid, slot in surfaces:
            reserve(oid, slot)
            warnings.extend(stack.enter_context(materials.staged_preview(applier, oid, slot)))
        for oid, slot, page in atlases:
            obj = reserve(oid, slot)
            mat = lightmaps.preview_material(obj, page)
            image = next(n.image for n in mat.node_tree.nodes if n.type == "TEX_IMAGE")
            stack.callback(bpy.data.images.remove, image)
            stack.callback(bpy.data.materials.remove, mat)
            stack.enter_context(materials.preview(obj, slot, mat))
        result = capture(applier.scene, camera, request, directory)
    return result, warnings
