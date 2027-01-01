# SPDX-License-Identifier: GPL-2.0-or-later
"""Paired base meshes. Routing never establishes Blender ownership."""
import hashlib
import json
import re

import bpy
import numpy as np

from . import apply, catalog126 as catalog, mesh_assets as assets

SOURCE = "blendity_source127"
MODE = "blendity_instance127"
LAYOUT = "blendity_layout127"


def route(msg):
    source = msg.get("meshSource")
    mode = msg.get("instanceMode", "follow")
    level = msg.get("level", 0)
    if (not isinstance(source, str) or not re.fullmatch(r"mesh_[1-9][0-9]{0,19}", source)
            or int(source[5:]) >= 2**64 or type(level) is not int or level != 0
            or mode not in ("follow", "frozen", "unlinked")):
        raise ValueError("Invalid Blender mesh source, level or instance mode")
    return source, mode


def _check_object(target, obj):
    oid = int(obj["blendity_id"])
    record = json.loads(target.collection.get("blendity_record126_" + str(oid), "{}"))
    if (target._get(oid) != obj or not record.get("token") or record["token"] != obj.get("blendity_owner126")
            or record.get("state") != "live" or obj.library or obj.override_library
            or len(obj.users_collection) != 1 or obj.mode != "OBJECT" or obj.vertex_groups
            or any(m.type == "ARMATURE" for m in obj.modifiers)
            or not assets.owned_data(obj) or assets.protect_binding(obj)
            or any(slot.link == "OBJECT" for slot in obj.material_slots)):
        raise ValueError("Preserving local Blender placement, rig or material override")


def _check_data(target, obj):
    _check_object(target, obj)
    if not apply._clean_material_graphs(obj):
        raise ValueError("Preserving local Blender material changes")
    apply._check_geometry(obj)
    return catalog.before_change(target, obj.data)


def _followers(target, source, *, allow_detach=False):
    # Check every reference before writing. An Alt-D copy can inherit the
    # original's properties without having its own placement record.
    group = []
    for oid, other in list(target.objects.items()):
        try:
            follows = other.get(SOURCE) == source and other.get(MODE) == "follow"
        except ReferenceError:
            target._get(oid)  # Forget a deleted Blender object.
            continue
        if follows and target._get(oid) is not None:
            _check_object(target, other)
            group.append(other)
    if group:
        mesh = group[0].data
        if any(o.data != mesh for o in group) or (not allow_detach and mesh.users != len(group)):
            raise ValueError("Preserving unverified linked Blender data")
        _check_data(target, group[0])
    return group


def _layout(md):
    digest = hashlib.sha256()
    digest.update(repr((len(md.co), md.has_uv)).encode())
    for values in (md.loops, md.slots, md.uv, md.uv2, md.normals):
        if values is None:
            digest.update(b"absent")
            continue
        digest.update(repr(values.shape).encode())
        digest.update(values.tobytes())
    return digest.hexdigest()


def _positions(target, mesh, positions, packet=None):
    before = catalog.before_change(target, mesh)
    old = np.empty(len(mesh.vertices) * 3, np.float32)
    mesh.vertices.foreach_get("co", old)
    saved = {k: mesh.get(k) for k in (assets._SOURCE, "blendity_geometry126", catalog.TAG)}
    try:
        mesh.vertices.foreach_set("co", apply.to_blender(positions).ravel())
        mesh.update()
        if packet is None:
            mesh.pop(assets._SOURCE, None)
        else:
            mesh[assets._SOURCE] = packet
        mesh["blendity_geometry126"] = apply._geometry_stamp(mesh)
        catalog.changed(mesh, before)
        catalog.before_change(target, mesh)
    except Exception:
        mesh.vertices.foreach_set("co", old)
        mesh.update()
        for key, value in saved.items():
            if value is None:
                mesh.pop(key, None)
            else:
                mesh[key] = value
        raise


def deform(target, obj, msg, att):
    source, mode = route(msg)
    if obj.get(MODE) in ("frozen", "unlinked"):
        return
    if mode != "follow" or obj.get(SOURCE) != source or obj not in _followers(target, source):
        raise ValueError("Expected a full Blender mesh before deform")
    positions = assets.deform_positions(att, msg["verts"])
    if source == f"mesh_{msg['id']}":
        _positions(target, obj.data, positions)


def _bind(objects, mesh, source, mode, topology):
    saved = []
    try:
        for obj in objects:
            keys = (SOURCE, MODE, assets._BINDING, "blendity_topology", "blendity_verts")
            saved.append((obj, obj.data, {k: obj.get(k) for k in keys}))
            if obj.data != mesh:
                obj.data = mesh
            assets.bind_generated(obj)
            obj[SOURCE], obj[MODE] = source, mode
            obj["blendity_topology"], obj["blendity_verts"] = topology, len(mesh.vertices)
    except Exception:
        for obj, old, props in reversed(saved):
            obj.data = old
            for key, value in props.items():
                if value is None:
                    obj.pop(key, None)
                else:
                    obj[key] = value
        raise


def _detach(target, obj, source, mode):
    if obj.data.users == 1:
        _bind([obj], obj.data, source, mode, obj.get("blendity_topology", ""))
        return
    # Never change the original's users other than this placement. A copy
    # inherits catalog properties, so allocate a distinct binding before use.
    mesh = obj.data.copy()
    try:
        assets.mark_generated(mesh)
        catalog.mark(target, mesh, "Meshes", obj["blendity_id"])
        catalog.before_change(target, mesh)
        _bind([obj], mesh, source, mode, obj.get("blendity_topology", ""))
    except Exception:
        if not mesh.users:
            bpy.data.meshes.remove(mesh, do_unlink=False)
        raise


def archive(target, obj):
    # Restore makes this snapshot visible again. The next full packet can
    # rejoin the latest active data after the owner record becomes live.
    _check_data(target, obj)
    _detach(target, obj, obj[SOURCE], "frozen")


def install(target, obj, msg, att, md, materials):
    source, mode = route(msg)
    if obj.get(MODE) == "unlinked":
        return
    item = _check_data(target, obj)
    if mode != "follow" and item["state"] != "placeholder":
        _detach(target, obj, source, mode)
        return

    followers = _followers(target, source, allow_detach=True) if mode == "follow" else []
    active = followers[0].data if followers else None
    old = obj.data
    topology = str(msg.get("topology", ""))
    layout = _layout(md)
    packet = assets._source(msg, att)
    materials = list(materials)
    if active is not None and list(active.materials) != materials and (len(followers) > 1 or obj not in followers):
        raise ValueError("Shared Blender placements require compatible material slots")
    # Revisions are per placement. A later-arriving follower can carry
    # older coordinates or topology, even after it has joined this source.
    if active is not None and source != f"mesh_{msg['id']}":
        if obj in followers:
            return True
        _bind([obj], active, source, mode, followers[0].get("blendity_topology", ""))
        _retire(target, old, active, item)
        return True
    # A full packet can elect a different source. Stage before switching
    # groups so the previous source and its other users remain untouched.
    if (obj in followers and active.users == len(followers) and active.get(LAYOUT) == layout
            and list(active.materials) == materials):
        if active.get(assets._SOURCE) != packet:
            _positions(target, active, md.co, packet)
        mesh = active
    else:
        mesh = apply._stage_mesh(obj.name, md, materials)
    try:
        if mesh != active:
            assets.remember_static(mesh, msg, att)
            mesh[LAYOUT] = layout
            mesh["blendity_geometry126"] = apply._geometry_stamp(mesh)
            catalog.mark(target, mesh, "Meshes", obj["blendity_id"])
            catalog.before_change(target, mesh)
        if obj not in followers:
            followers.append(obj)
        _bind(followers, mesh, source, mode, topology)
    except Exception:
        if mesh != active and not mesh.users:
            bpy.data.meshes.remove(mesh, do_unlink=False)
        raise
    if active is not None and active != old and active != mesh and not active.users:
        catalog.supersede(target, active, mesh)
    _retire(target, old, mesh, item)
    return True


def _retire(target, old, mesh, item):
    if old == mesh or old.users:
        return
    if item["state"] == "placeholder":
        bpy.data.meshes.remove(old, do_unlink=False)
    else:
        catalog.supersede(target, old, mesh)
