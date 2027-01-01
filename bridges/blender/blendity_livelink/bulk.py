# SPDX-License-Identifier: GPL-2.0-or-later
"""Session-local static asset and atlas imports into isolated Blender preview collections."""
import json
import math
import re
import struct
from contextlib import ExitStack

import bpy
import numpy as np

from . import apply, glb, lightmaps, mesh_assets, surfaces
from .stream import _unique

_MAX = (1 << 64) - 1
_CHANNELS = ("BaseColor", "Emission", "DetailColor", "Normal", "DetailNormal", "Metallic",
             "Roughness", "Occlusion", "Opacity", "DetailMask", "Height", "SeamA", "SeamB")


def check(ok, why):
    if not ok:
        raise ValueError(why)


def number(value):
    check(isinstance(value, str) and re.fullmatch(r"[1-9][0-9]{0,19}", value)
          and int(value) <= _MAX, "Invalid bulk ID")
    return int(value)


def owner(a, oid):
    obj = a._get(oid)
    check(obj and obj.type == "MESH" and obj.mode == "OBJECT" and not obj.modifiers
          and not obj.data.shape_keys and not obj.get("blendity_override")
          and str(obj.get("blendity_id")) == str(oid) and not obj.data.library
          and not mesh_assets.preserve_materials(obj), "Missing, shared or overridden bulk owner")
    check(sum(str(o.get("blendity_id")) == str(oid) for o in a.collection.objects) == 1,
          "Ambiguous bulk owner")
    return obj


def world(obj):
    # Inverse of the Live Link X reflection followed by glTF Y-up to Blender Z-up.
    m = np.asarray(obj.matrix_world, dtype=np.float32)
    axes = (0, 2, 1, 3)
    signs = np.array([-1, 1, -1, 1], np.float32)
    out = m[np.ix_(axes, axes)] * signs[:, None] * signs
    out[out == 0] = 0
    return out.T.ravel()


def placement(matrix):
    h = (0x9E3779B97F4A7C15 + 0x632BE59BD9B4E019) & _MAX
    for bits in struct.unpack("<16I", struct.pack("<16f", *matrix)):
        h = ((h ^ bits) * 1099511628211) & _MAX
        h ^= h >> 29
    return h or 1


def triangles(mesh):
    check(0 < len(mesh.loops) == 3 * len(mesh.polygons) <= 300000, "Expected static triangles")
    xyz = np.empty(3 * len(mesh.vertices), np.float32)
    mesh.vertices.foreach_get("co", xyz)
    indices = np.empty(len(mesh.loops), np.int32)
    mesh.loops.foreach_get("vertex_index", indices)
    return xyz.reshape(-1, 3), indices


def _remove(group, data):
    # Cleanup follows publication. A retained or manually removed copy
    # cannot invalidate a transaction which is already visible.
    try:
        if not data.users:
            group.remove(data)
    except (ReferenceError, RuntimeError):
        pass


def _new(stack, group, data):
    stack.callback(_remove, group, data)
    return data


def publish(a, route, staged, replaced, revision):
    """Install all or none. No material writes on the user's source mesh."""
    folder = getattr(a, route + "_folder", None)
    if folder is not None:
        check(folder.users == 1 and a.scene.collection.children.get(folder.name) == folder,
              "Preview collection moved or shared")
    else:
        folder = bpy.data.collections.new("Blendity " + route + " preview")
        folder.hide_render = True
        folder.hide_viewport = True
        a.scene.collection.children.link(folder)
        setattr(a, route + "_folder", folder)
    for old in replaced:
        check(old.users == 1 and folder.objects.get(old.name) == old and not old.get("blendity_override")
              and not old.data.get("blendity_override") and not old.modifiers and not old.animation_data,
              "Preview edited or moved")
    with ExitStack() as rollback:
        for oid, obj in staged.items():
            obj["blendity_preview_owner"] = str(oid)
            obj["blendity_revision"] = str(revision)
            obj["blendity_scene"] = a.binding["scene"]
            folder.objects.link(obj)
            rollback.callback(folder.objects.unlink, obj)
        for old in replaced:
            folder.objects.unlink(old)
            rollback.callback(folder.objects.link, old)
        rollback.pop_all()


def _image(stack, raw):
    header, _, pixels = raw.partition(b"\n")
    check(re.fullmatch(rb"[1-9][0-9]{0,4} [1-9][0-9]{0,4} [01]", header), "Invalid RGBA header")
    w, h, srgb = map(int, header.split())
    check(w * h * 4 == len(pixels), "Invalid RGBA length")
    image = _new(stack, bpy.data.images, bpy.data.images.new("Blendity RGBA", w, h, alpha=True))
    image.colorspace_settings.name = "sRGB" if srgb else "Non-Color"
    image.alpha_mode = "STRAIGHT" if srgb else "CHANNEL_PACKED"
    image.pixels.foreach_set(np.frombuffer(pixels, np.uint8).astype(np.float32) / 255)
    image.update()
    image.pack()
    return image


def material(stack, entries, ids, mesh):
    template = json.loads(entries[ids[0]][1].decode(), object_pairs_hook=_unique)
    s, channels = template["ll125_surface"], template["channels"]
    check(len(channels) == len(ids) - 1 and all(type(i) is int and 0 <= i < len(_CHANNELS)
          for i in channels) and channels == sorted(set(channels)), "Invalid texture order")
    check(type(s["alpha"]) is int and 0 <= s["alpha"] <= 2 and s["normal_strength"] == 1,
          "Unsupported surface controls")
    spec = {k: s[k] for k in ("version", "opacity", "cutoff", "double_sided", "emission_strength")}
    spec["alpha"] = ("Opaque", "Mask", "Blend")[s["alpha"]]
    spec["maps"] = {_CHANNELS[i]: s["maps"][i] for i in channels}
    images = {_CHANNELS[i]: entries[k][2] for i, k in zip(channels, ids[1:])}
    constants = spec["constants"] = {}

    def byte(v, color=False):
        check(type(v) in (int, float) and 0 <= v <= 1, "Unsupported surface constant")
        if color:
            v = 12.92 * v if v <= .0031308 else 1.055 * v ** (1 / 2.4) - .055
        return round(255 * v)

    for name, key in (("BaseColor", "base"), ("Emission", "emission")):
        if name not in images:
            constants[name] = [byte(v, True) for v in s[key]] + [255]
    for key in ("Metallic", "Roughness"):
        if key not in images:
            constants[key] = [byte(s[key.lower()]), 0, 0, 255]
    mat, warnings = surfaces.build_material(spec, images, [uv.name for uv in mesh.uv_layers])
    _new(stack, bpy.data.materials, mat)
    check(not warnings, "Unsupported material conversion")
    return mat


def geometry(stack, obj, raw, slots):
    xyz, loops = triangles(obj.data)
    check(len(xyz) <= 1024 and len(loops) <= 3072, "Oversized static geometry")
    doc, _ = glb.parse(raw)
    prims = doc["meshes"][0]["primitives"]
    check(len(prims) <= 8 and all("_VERT" in p["attributes"] and not p.get("targets")
          and "JOINTS_0" not in p["attributes"] for p in prims), "Expected static GLB")
    md = glb.MeshData(raw, len(xyz))
    check(np.array_equal(loops, md.loops) and np.allclose(xyz, apply.to_blender(md.co), atol=1e-6)
          and np.isfinite(md.uv).all() and np.isfinite(md.normals).all()
          and md.slots.min() >= 0 and md.slots.max() < slots, "Geometry differs from receiver")
    mesh = _new(stack, bpy.data.meshes, bpy.data.meshes.new("Blendity shared geometry"))
    apply.fill_mesh(mesh, md)
    apply._replace_materials(mesh, [None] * slots)
    return mesh


def assets(a, msg, att):
    bpy.context.view_layer.update()
    body = msg["body"]
    oid, revision = number(msg["owner"]), number(msg["revision"])
    check(not att and revision > getattr(a, "asset_revision", 0), "Stale asset revision")
    entries = getattr(a, "assets", {}).copy()
    instances = getattr(a, "instances", {}).copy()
    mats = getattr(a, "asset_materials", {}).copy()
    old = instances.pop(oid, None)
    ids = tuple(map(number, body["ids"]))
    keys = body["material_keys"]
    check(type(body["remove"]) is bool and isinstance(keys, list) and len(keys) <= 8
          and len(ids) <= 113 and len(body["create"]) <= len(ids), "Invalid asset list")
    staged = {}
    with ExitStack() as stack:
        if body["remove"]:
            check(not ids and not keys, "Invalid asset removal")
        else:
            obj = owner(a, oid)
            matrix = body["world"]
            check(len(matrix) == 16 and all(type(v) in (float, int) and math.isfinite(v) for v in matrix)
                  and np.allclose(matrix, world(obj), atol=1e-5) and type(body["triggers"]) is bool,
                  "Asset placement changed")
            groups = [tuple(map(number, k.split("/"))) for k in keys]
            check(ids and groups and ids[1:] == tuple(i for group in groups for i in group),
                  "Material instance key mismatch")
            created = 0
            for item in body["create"]:
                key, kind, payload = number(item["id"]), item["kind"], item["hex"]
                check(key in ids and key not in entries and kind in ("geometry", "texture", "material")
                      and isinstance(payload, str) and re.fullmatch("[0-9a-f]+", payload),
                      "Duplicate or invalid asset")
                raw = bytes.fromhex(payload)
                created += len(raw)
                check(created <= 28 << 10, "Asset payload too large")
                resource = None
                if kind == "texture":
                    resource = _image(stack, raw)
                if kind == "geometry":
                    resource = geometry(stack, obj, raw, len(groups))
                entries[key] = (kind, raw, resource)
            kind, _, mesh = entries[ids[0]]
            check(kind == "geometry" and len(mesh.materials) == len(groups), "Invalid shared geometry")
            xyz, loops = triangles(obj.data)
            shared, indices = triangles(mesh)
            check(np.array_equal(loops, indices) and xyz.shape == shared.shape
                  and np.allclose(xyz, shared, atol=1e-6), "Shared mesh does not match owner")
            preview = _new(stack, bpy.data.objects, bpy.data.objects.new("Asset " + str(oid), mesh))
            preview.matrix_world = obj.matrix_world
            preview["blendity_triggers_metadata"] = body["triggers"]
            for slot, group in zip(preview.material_slots, groups):
                check(entries[group[0]][0] == "material" and all(entries[i][0] == "texture"
                      for i in group[1:]), "Wrong asset kind")
                if group not in mats:
                    mats[group] = material(stack, entries, group, mesh)
                slot.link = "OBJECT"
                slot.material = mats[group]
                stack.callback(setattr, slot, "material", None)
            staged[oid] = preview
            instances[oid] = (preview, ids, groups)
        used = {i for _, row, _ in instances.values() for i in row}
        retired = list(map(number, body["retire"]))
        check(len(set(retired)) == len(retired) and set(entries) - used == set(retired),
              "Asset retirement conflicts with live references")
        unused = [entries.pop(i) for i in retired]
        check(sum(len(v[1]) for v in entries.values()) <= 64 << 20, "Asset cache full")
        publish(a, "assets", staged, [old[0]] if old else [], revision)
        stack.pop_all()
    a.assets, a.instances, a.asset_revision = entries, instances, revision
    used_keys = {k for _, _, groups in instances.values() for k in groups}
    a.asset_materials = {k: mat for k, mat in mats.items() if k in used_keys}
    a.status125 = "Static asset preview updated"
    if old:
        _remove(bpy.data.objects, old[0])
    for key in mats.keys() - used_keys:
        _remove(bpy.data.materials, mats[key])
    for kind, _, resource in unused:
        if resource is not None:
            _remove(bpy.data.meshes if kind == "geometry" else bpy.data.images, resource)


def _uv(mesh, data):
    xyz, loops = triangles(mesh)
    check(len(data) == len(loops) * 28, "Wrong corner count")
    records = np.frombuffer(data, dtype=[("v", "<u4"), ("loop", "<u4"), ("xyz", "<f4", 3), ("uv", "<f4", 2)])
    v = records["v"]
    uv = records["uv"]
    # Geometry is in native axes. Legacy GLB reverses winding and groups by
    # material, so match each triangle by vertex IDs, then scatter to loops.
    check(v.max() < len(xyz) and np.allclose(records["xyz"] * (-1, 1, 1), xyz[v][:, (0, 2, 1)] * (1, 1, -1),
          atol=1e-5), "Stale corner geometry")
    lightmaps.validate_charts(uv)
    source = {}
    for i, tri in enumerate(loops.reshape(-1, 3)):
        source[tuple(sorted(tri))] = i * 3
    out = np.empty_like(uv)
    identities = {}
    for i in range(0, len(v), 3):
        tri = v[i:i+3]
        start = source.pop(tuple(sorted(tri)), None)
        check(start is not None and len(set(tri)) == 3, "Ambiguous or missing triangle")
        for j, vertex in enumerate(tri):
            loop = int(records["loop"][i+j])
            record = (vertex, *uv[i+j])
            check(loop < 2**31 and identities.setdefault(loop, record) == record, "Conflicting source loop")
            out[start + list(loops[start:start+3]).index(vertex)] = uv[i+j]
    return out


def _atlas_object(stack, obj, uv, preview):
    mesh = _new(stack, bpy.data.meshes, obj.data.copy())
    name = mesh_assets.UV2_NAME
    layer = mesh.uv_layers.get(name) or mesh.uv_layers.new(name=name, do_init=False)
    layer.uv.foreach_set("vector", uv.ravel())
    item = _new(stack, bpy.data.objects, bpy.data.objects.new("Atlas " + obj.name, mesh))
    item.matrix_world = obj.matrix_world
    # _uv already validated the same triangles before scattering to this copy.
    mat = lightmaps._preview_material(preview, name)
    image = next(n.image for n in mat.node_tree.nodes if n.type == "TEX_IMAGE")
    # On rollback the copied mesh must lose its material before its image is freed.
    _new(stack, bpy.data.images, image)
    _new(stack, bpy.data.materials, mat)
    stack.callback(mesh.materials.clear)
    mesh.materials.clear()
    mesh.materials.append(mat)
    return item, mesh, mat, image


def bake_content(pages, bindings, corners, clears, lights):
    # The page key already covers the complete BAP1 record.
    digest = 14695981039346656037

    def feed(data):
        nonlocal digest
        for byte in data:
            digest = ((digest ^ byte) * 1099511628211) & _MAX

    for records in (pages, bindings, corners):
        feed(struct.pack("<Q", len(records)))
        for key, data in sorted(records.items()):
            feed(struct.pack("<QQ", key, len(data)))
            if records is not pages:
                feed(data)
    for ids in (clears, lights):
        feed(struct.pack("<Q", len(ids)))
        for key in ids:
            feed(struct.pack("<Q", key))
    return str(digest)


def atlas(a, msg, att):
    bpy.context.view_layer.update()
    revision = number(msg["revision"])
    latest = getattr(a, "atlas_revision", 0)
    check(revision >= latest, "Stale atlas generation")
    body = msg["body"]
    offset = 0

    def records(name, field):
        nonlocal offset
        result = {}
        for row in body[name]:
            key, size = number(row[field]), row["size"]
            check(type(size) is int and size > 0 and offset + size <= len(att)
                  and key not in result, "Invalid atlas range")
            result[key] = att[offset:offset + size]
            offset += size
        return result

    pages = records("pages", "id")
    bindings = records("bindings", "owner")
    corners = records("corners", "owner")
    clears = list(map(number, body["clears"]))
    lights = list(map(number, body["directLights"]))
    check(all(a._get(oid) is not None and a._get(oid).type == "LIGHT" for oid in lights),
          "Unresolved direct light")
    check(offset == len(att) and corners.keys() <= bindings.keys() and not set(clears) & bindings.keys()
          and len(set(clears)) == len(clears) and len(set(lights)) == len(lights), "Invalid atlas manifest")
    complete = "bake127" in body
    if hasattr(a, "atlas_owner"):
        check(complete, "Paired atlas requires a complete revision")
    if complete:
        check((bindings or (clears and not lights)) and corners.keys() == bindings.keys() and
              body["bake127"] == bake_content(pages, bindings, corners, clears, lights),
              "Invalid bake revision")
        for oid in bindings:
            if hasattr(a, "atlas_owner"):
                check(a.atlas_owner(oid) is not None, "Missing paired owner")
    if revision == latest:
        check(complete and body["bake127"] == getattr(a, "atlas_content", None)
              and pages == a.atlas_pages, "Conflicting atlas replay")
        return True
    cache = {} if complete else getattr(a, "atlas_pages", {}).copy()
    for key, page in pages.items():
        check(cache.get(key, page) == page, "Atlas page identity reused")
        cache[key] = page
    active = getattr(a, "atlas_items", {}).copy()
    retired = [active.pop(oid) for oid in clears if oid in active]
    if complete:
        check(active.keys() <= bindings.keys(), "Missing renderer or clear")
    staged = {}
    lighting_epoch = getattr(a, "lighting_epoch", 0)
    previous = getattr(a, "atlas_lighting", None)
    check(sum(map(len, corners.values())) <= 300000 * 28 and len(bindings) <= 1024,
          "Oversized atlas update")
    # Each preview has a packed image, even when owners share a page.
    total = sum(len(cache[row[0]]) for oid, row in active.items() if oid not in bindings)
    ready = {}
    for oid, binding in bindings.items():
        check(len(binding) == 56, "Invalid BAB1 length")
        page, geometry_id, placed, lighting = struct.unpack_from("<4Q", binding, 4)
        obj = owner(a, oid)
        check(page in cache and placement(world(obj)) == placed, "Missing page or stale placement")
        old = active.get(oid)
        stream = corners.get(oid)
        if old and old[1] == geometry_id:
            check(stream is None or stream == old[4], "Conflicting UV revision")
            stream = old[4]
        check(stream is not None, "Missing atlas corners")
        check(previous != lighting or a.atlas_epoch == lighting_epoch, "Stale lighting revision")
        total += len(cache[page])
        check(total <= 64 << 20, "Decoded preview budget exceeded")
        preview = lightmaps.decode_bound(cache[page], binding)
        check(preview.direct == bool(lights), "Mismatched direct lighting")
        ready[oid] = (obj, _uv(obj.data, stream), preview)
        if old:
            retired.append(old)
        active[oid] = (page, geometry_id, placed, lighting, stream)
    used = {item[0] for item in active.values()}
    check(pages.keys() <= used and len({item[3] for item in active.values()}) <= 1,
          "Unbound page or inconsistent lighting")
    check(sum(len(cache[i]) for i in used) + sum(len(v[4]) for v in active.values()) <= 64 << 20,
          "Atlas cache full")
    with ExitStack() as stack:
        for oid, (obj, uv, preview) in ready.items():
            resources = _atlas_object(stack, obj, uv, preview)
            staged[oid] = resources[0]
            active[oid] += (resources,)
        publish(a, "atlas", staged, [row[5][0] for row in retired], revision)
        stack.pop_all()
    a.atlas_lighting = next((v[3] for v in active.values()), None)
    # A clear does not revalidate the lighting of surviving owners.
    if bindings or not active:
        a.atlas_epoch = lighting_epoch
    a.atlas_items, a.atlas_revision = active, revision
    a.atlas_content = body.get("bake127")
    a.atlas_pages = {i: cache[i] for i in used}
    a.status125 = "Atlas preview updated"
    for row in retired:
        for group, item in zip((bpy.data.objects, bpy.data.meshes, bpy.data.materials, bpy.data.images), row[5]):
            _remove(group, item)


def reset125(a):
    # Release only generated, still-isolated preview resources. User-linked
    # copies and overrides remain in the file, outside the next session.
    for route in ("assets", "atlas"):
        folder = getattr(a, route + "_folder", None)
        if folder is None:
            continue
        try:
            if folder.users != 1 or a.scene.collection.children.get(folder.name) != folder:
                continue
            if route == "assets":
                items = [(row[0],) for row in a.instances.values()]
            else:
                items = [row[5] for row in a.atlas_items.values()]
            for resources in items:
                obj = resources[0]
                if (obj.users != 1 or folder.objects.get(obj.name) != obj or obj.animation_data
                        or obj.modifiers or obj.get("blendity_override") or obj.data.get("blendity_override")):
                    continue
                folder.objects.unlink(obj)
                for group, item in zip((bpy.data.objects, bpy.data.meshes, bpy.data.materials, bpy.data.images),
                                       resources):
                    _remove(group, item)
            if not folder.objects and not folder.children:
                a.scene.collection.children.unlink(folder)
                _remove(bpy.data.collections, folder)
        except ReferenceError:
            continue
    for mat in getattr(a, "asset_materials", {}).values():
        _remove(bpy.data.materials, mat)
    for kind, _, resource in getattr(a, "assets", {}).values():
        if resource is not None:
            _remove(bpy.data.meshes if kind == "geometry" else bpy.data.images, resource)
    a.atlas_content = None
    a.atlas_lighting = None
    for name in ("assets", "instances", "asset_materials", "atlas_items", "atlas_pages"):
        setattr(a, name, {})
    a.asset_revision = a.atlas_revision = 0
    a.assets_folder = a.atlas_folder = None


LL125_HANDLERS = {"assets": (1, assets), "atlas": (1, atlas)}
