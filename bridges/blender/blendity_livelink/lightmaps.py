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


_MAX_TRIANGLES = 100000
_MAX_WORK = 8000000


def _side(a, b, p):
    return (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])


def _separates(tri, other):
    # Both triangles are counterclockwise. A supporting edge separates their
    # interiors even if the other triangle touches it at a point or along a run.
    for i, a in enumerate(tri):
        b = tri[i - 1]
        if all(_side(b, a, p) <= 0 for p in other):
            return True
    return False


def _bounds(tri):
    xs, ys = zip(*tri)
    return min(xs), min(ys), max(xs), max(ys)


def _intersects(a, b):
    return a[0] < b[2] and b[0] < a[2] and a[1] < b[3] and b[1] < a[3]


def _index(boxes, start, end):
    # Split at the median along the widest spread of centers. This separates
    # stacked full-width strips even when their union is wider than tall.
    group = boxes[start:end]
    x0 = min(box[0] for box in group)
    y0 = min(box[1] for box in group)
    x1 = max(box[2] for box in group)
    y1 = max(box[3] for box in group)
    children = ()
    if end - start > 8:
        xs = [box[0] + box[2] for box in group]
        ys = [box[1] + box[3] for box in group]
        axis = int(max(ys) - min(ys) > max(xs) - min(xs))
        group.sort(key=lambda box: box[axis] + box[axis + 2])
        boxes[start:end] = group
        middle = (start + end) // 2
        children = (_index(boxes, start, middle), _index(boxes, middle, end))
    return (x0, y0, x1, y1), start, end, children


def _check_overlap(boxes):
    tree = _index(boxes, 0, len(boxes))
    work = _MAX_WORK
    for i, box in enumerate(boxes):
        pending = [tree]
        while pending:
            bounds, start, end, children = pending.pop()
            work -= 1
            if work < 0:
                raise ValueError("UV2 overlap check exceeds work limit")
            if end <= i + 1 or not _intersects(box, bounds):
                continue
            if children:
                pending.extend(children)
                continue
            first = max(i + 1, start)
            work -= end - first
            if work < 0:
                raise ValueError("UV2 overlap check exceeds work limit")
            for j in range(first, end):
                other = boxes[j]
                if (_intersects(box, other) and not _separates(box[4], other[4])
                        and not _separates(other[4], box[4])):
                    raise ValueError("Overlapping UV2 triangles")


def validate_charts(uv):
    """Check one owner's float32 triangle corners in the unit square."""
    if not uv.size or uv.size % 6 or uv.size > 6 * _MAX_TRIANGLES:
        raise ValueError("Invalid UV2 triangle count or triangle limit exceeded")
    if not ((uv >= 0) & (uv <= 1)).all():
        raise ValueError("UV2 outside atlas domain")
    # Every float32 is a multiple of 2^-149. Scaling in float64 is exact,
    # then Python integers preserve the sign even for near-collinear edges.
    points = uv.reshape(-1, 3, 2).astype(np.float64) * (2.0 ** 149)
    boxes = []
    for corners in points:
        tri = tuple((int(x), int(y)) for x, y in corners)
        area = _side(*tri)
        if not area:
            raise ValueError("Degenerate UV2 triangle")
        if area < 0:
            tri = tri[::-1]
        boxes.append((*_bounds(tri), tri))
    _check_overlap(boxes)


def check_uv(obj, uv_name):
    if obj.type != 'MESH' or obj.mode != 'OBJECT' or obj.modifiers or obj.data.shape_keys:
        raise ValueError("Requires static mesh in Object Mode")
    layer = obj.data.uv_layers.get(uv_name)
    if not layer or not len(obj.data.loops):
        raise ValueError("Missing lightmap UV layer " + uv_name)
    if len(obj.data.loops) > 3 * _MAX_TRIANGLES:
        raise ValueError("UV2 loop limit exceeded")
    obj.data.calc_loop_triangles()
    triangles = obj.data.loop_triangles
    if not 0 < len(triangles) <= _MAX_TRIANGLES:
        raise ValueError("Invalid UV2 triangle count or triangle limit exceeded")
    coords = np.empty(len(obj.data.loops) * 2, np.float32)
    layer.uv.foreach_get("vector", coords)
    loops = np.empty(len(triangles) * 3, np.int32)
    triangles.foreach_get("loops", loops)
    if loops.min() < 0 or loops.max() >= len(obj.data.loops):
        raise ValueError("Invalid UV2 loop triangles")
    validate_charts(coords.reshape(-1, 2)[loops])


def preview_material(obj, preview, uv_name="Blendity UV2"):
    """Return an unattached material for a disposable copy. No live BSDF contribution."""
    check_uv(obj, uv_name)
    return _preview_material(preview, uv_name)


def _preview_material(preview, uv_name):
    """Build only after validating the native or transmitted triangles."""
    import bpy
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
