# SPDX-License-Identifier: GPL-2.0-or-later
"""Explicit static atlas inspection. Only decode runs outside Blender's main thread."""
from typing import NamedTuple
import struct

import numpy as np


class Preview(NamedTuple):
    rgba: np.ndarray
    st: tuple
    direct: bool


def decode(page_bytes, binding_bytes, trusted_binding_bytes):
    """Caller supplies independent current owner metadata and immutable wire bytes."""
    if not all(isinstance(b, bytes) for b in (page_bytes, binding_bytes, trusted_binding_bytes)):
        raise ValueError("Expected immutable atlas bytes")
    if len(binding_bytes) != 56 or binding_bytes != trusted_binding_bytes:
        raise ValueError("Missing or stale atlas binding")
    return decode_bound(page_bytes, binding_bytes)


def decode_bound(page_bytes, binding_bytes):
    """Decode after the receiver has matched the envelope, placement and owner."""
    if len(binding_bytes) != 56:
        raise ValueError("Invalid atlas binding size")
    tag, page, geometry, placement, lighting, density, *st = struct.unpack("<4s4Q5f", binding_bytes)
    if (tag != b"BAB1" or not all((page, geometry, placement, lighting))
            or not np.isfinite([density, *st]).all() or density <= 0):
        raise ValueError("Invalid atlas identity or density")
    for scale, offset in zip(st[:2], st[2:]):
        if not (0 <= offset <= 1 and 0 < scale <= np.float32(1 - offset)
                and np.float32(scale + offset) > offset):
            raise ValueError("Invalid atlas rectangle")
    if len(page_bytes) < 48:
        raise ValueError("Missing atlas header")
    tag, w, h, flags, *lights = struct.unpack_from("<4s3I4Q", page_bytes)
    if tag != b"BAP1" or not (1 <= w <= 2048 and 1 <= h <= 2048):
        raise ValueError("Invalid atlas dimensions or format")
    if flags not in (0, 4) or any(lights):
        raise ValueError("Only color pages supported. Rebuild without direction or shadow mask")
    if len(page_bytes) != 48 + w * h * 12:
        raise ValueError("Wrong atlas payload length")
    digest = 14695981039346656037
    for byte in page_bytes:
        digest = ((digest ^ byte) * 1099511628211) & 0xffffffffffffffff
    if digest != page:
        raise ValueError("Atlas page identity mismatch")
    rgb = np.frombuffer(page_bytes, "<f4", offset=48).reshape(h, w, 3)
    if not np.isfinite(rgb).all() or rgb.min() < 0:
        raise ValueError("Invalid HDR lighting")
    rgba = np.ones((h, w, 4), np.float32)
    rgba[:, :, :3] = rgb
    return Preview(rgba, tuple(st), bool(flags))


def check_uv(obj, uv_name):
    if obj.type != 'MESH' or obj.mode != 'OBJECT' or obj.modifiers or obj.data.shape_keys:
        raise ValueError("Requires static mesh in Object Mode")
    layer = obj.data.uv_layers.get(uv_name)
    if not layer or not len(obj.data.loops):
        raise ValueError("Missing lightmap UV layer " + uv_name)
    coords = np.empty(len(obj.data.loops) * 2, np.float32)
    layer.uv.foreach_get("vector", coords)
    if not ((coords >= 0) & (coords <= 1)).all():
        raise ValueError("UV2 outside atlas domain")


def preview_material(obj, preview, uv_name="Blendity UV2"):
    """Return an unattached material for a disposable copy. No live BSDF contribution."""
    import bpy
    check_uv(obj, uv_name)
    h, w, _ = preview.rgba.shape
    name = "Blendity lighting " + ("direct + indirect" if preview.direct else "indirect only")
    image = bpy.data.images.new(name, w, h, float_buffer=True)
    mat = None
    try:
        image.colorspace_settings.name = 'Non-Color'
        image.pixels.foreach_set(preview.rgba.ravel())
        image.update()
        image.pack()
        mat = bpy.data.materials.new(name)
        mat.use_nodes = True
        tree = mat.node_tree
        tree.nodes.clear()
        uv = tree.nodes.new("ShaderNodeUVMap")
        uv.uv_map = uv_name
        mapping = tree.nodes.new("ShaderNodeMapping")
        mapping.inputs["Scale"].default_value = (*preview.st[:2], 1)
        mapping.inputs["Location"].default_value = (*preview.st[2:], 0)
        tex = tree.nodes.new("ShaderNodeTexImage")
        tex.image = image
        tex.extension = 'EXTEND'
        emission = tree.nodes.new("ShaderNodeEmission")
        output = tree.nodes.new("ShaderNodeOutputMaterial")
        for i, node in enumerate((uv, mapping, tex, emission, output)):
            node.location = (320 * (i - 4), 0)
        tree.links.new(uv.outputs["UV"], mapping.inputs["Vector"])
        tree.links.new(mapping.outputs["Vector"], tex.inputs["Vector"])
        tree.links.new(tex.outputs["Color"], emission.inputs["Color"])
        tree.links.new(emission.outputs[0], output.inputs["Surface"])
        return mat
    except Exception:
        if mat is not None:
            bpy.data.materials.remove(mat)
        bpy.data.images.remove(image)
        raise
