# SPDX-License-Identifier: GPL-2.0-or-later
"""Blender-side mesh attributes. Called on the main thread by the scoped receiver."""
import hashlib
import json
import uuid

import numpy as np

UV2_NAME = "Blendity UV2"
_SOURCE = "blendity_mesh_source_125"
_BINDING = "blendity_mesh_binding_126"
_NAME = "blendity_mesh_generated_name_126"


def mark_generated(mesh):
    """Called only for newly allocated receiver mesh data."""
    mesh[_BINDING] = uuid.uuid4().hex
    mesh[_NAME] = mesh.name_full


def bind_generated(obj):
    obj[_BINDING] = obj.data[_BINDING]


def owned_data(obj):
    mesh = obj.data
    binding = obj.get(_BINDING)
    # A local Make Single User or datablock rename keeps copied ID properties.
    # Leave it with the artist if the recorded datablock no longer matches.
    return bool(binding and mesh and not mesh.library and not mesh.override_library
                and mesh.get(_BINDING) == binding and mesh.get(_NAME) == mesh.name_full)


def protect_binding(obj):
    mesh = obj.data
    return bool(obj.get("blendity_override") or mesh.get("blendity_override")
                or mesh.override_library or (obj.get(_BINDING) and not owned_data(obj)))


def deform_positions(att, verts):
    if len(att) != 12 * verts:
        raise ValueError("invalid deform length")
    positions = np.frombuffer(att, dtype="<f4").reshape(verts, 3)
    if not np.isfinite(positions).all():
        raise ValueError("invalid deform positions")
    return positions


def write_uv2(me, md):
    """Populate a freshly staged mesh. Never overwrite an artist's UV layer."""
    if md.uv2 is None or not len(md.loops):
        return
    if me.users or me.library or len(me.loops) != len(md.loops) or me.attributes.get(UV2_NAME):
        raise ValueError("expected an unused matching mesh for lightmap UVs")
    uv = md.uv2.copy()
    uv[:, 1] = 1.0 - uv[:, 1]
    layers = me.uv_layers
    active = layers.active_index
    layer = layers.new(name=UV2_NAME, do_init=False)
    try:
        layer.uv.foreach_set("vector", uv.ravel())
    except Exception:
        layers.remove(layer)
        raise
    finally:
        if len(layers):
            layers.active_index = active


def _source(msg, att):
    # A replay check within one owned binding. Never infer instance ownership from content.
    header = [msg.get(k) for k in ("verts", "topology", "skin", "shapes")]
    digest = hashlib.sha256(json.dumps(header, sort_keys=True).encode())
    digest.update(att)
    return digest.hexdigest()


_RIG = "blendity_mesh_rig_125"
_SHAPES = "blendity_mesh_shapes_126"


def _rig(obj):
    keys = obj.data.shape_keys
    # Include in-place sculpt edits without persisting the key coordinates.
    names = []
    if keys:
        for key in keys.key_blocks:
            co = np.empty(3 * len(key.data), np.float32)
            key.data.foreach_get("co", co)
            names.append((key.name, hashlib.sha256(co).hexdigest()))
    arms = _armature_links(obj)
    return json.dumps([names, arms]) if names or arms else ""


def _armature_links(obj):
    return [(m.name, m.object.name if m.object else None) for m in obj.modifiers if m.type == "ARMATURE"]


def remember_modifier_links(obj):
    # Blender may suffix the live modifier name if another modifier has it.
    shapes, _ = json.loads(obj.data[_RIG])
    obj.data[_RIG] = json.dumps([shapes, _armature_links(obj)])


def remember(obj, msg, att):
    """Mark only a successfully applied mesh. Custom properties survive offline reopen."""
    obj.data[_SOURCE] = _source(msg, att)
    remember_rig(obj)
    remember_materials(obj)


def remember_static(mesh, msg, att):
    mesh[_SOURCE] = _source(msg, att)
    mesh[_RIG] = mesh[_SHAPES] = ""
    mesh[_SLOTS] = _slots(mesh)


def remember_rig(obj):
    obj.data[_RIG] = _rig(obj)
    keys = obj.data.shape_keys
    obj.data[_SHAPES] = json.dumps(_shape_names(keys)) if keys else ""


def _shape_names(keys):
    return [key.name for key in keys.key_blocks]


def may_animate_shapes(obj):
    """Compare key identity without reading a single coordinate."""
    mesh = obj.data
    keys = mesh.shape_keys
    if keys is None or mesh.library or mesh.users != 1 or mesh.is_editmode or protect_binding(obj):
        return False
    current = _shape_names(keys)
    if _SHAPES in mesh:
        return mesh[_SHAPES] == json.dumps(current)
    # 1.2.5 recorded names alongside coordinate digests.
    try:
        saved, _ = json.loads(mesh.get(_RIG, ""))
        return [name for name, _ in saved] == current
    except (TypeError, ValueError):
        return False


def preserve_existing(obj, msg, att, source=None):
    """Keep linked data and local rig edits. Caller resolves object ownership first."""
    me = obj.data
    if me is None:
        return False
    if me.library or me.users > 1 or me.is_editmode:
        return True
    if me.get(_SOURCE) == (source if source is not None else _source(msg, att)):
        return True
    # New or renamed local keys and armature relationships take priority.
    return me.get(_RIG, "") != _rig(obj) or preserve_materials(obj)


def preserve_deform(obj):
    """A positions packet must never edit every user of a linked instance."""
    return bool(obj.data.shape_keys or preserve_weights(obj))


def preserve_weights(obj):
    me = obj.data
    return bool(me.library or me.users > 1 or me.is_editmode or me.get(_RIG, "") != _rig(obj))


def deformed(obj):
    """The GLB's positions no longer describe this mesh, even at identical topology."""
    if _SOURCE in obj.data:
        del obj.data[_SOURCE]


_SLOTS = "blendity_mesh_slots_125"


def _slots(me):
    # Blender copies custom properties when duplicating a material. A name
    # change is a conflict hint only, never authority to bind another ID.
    return json.dumps([(m.get("blendity_key"), m.name_full) if m else None for m in me.materials])


def remember_materials(obj):
    """Record the receiver-owned slot sequence after assigning it."""
    obj.data[_SLOTS] = _slots(obj.data)


def preserve_materials(obj):
    me = obj.data
    if me.library or me.users > 1 or me.is_editmode:
        return True
    if any(slot.link == "OBJECT" for slot in obj.material_slots):
        return True
    if _SLOTS in me:
        return me[_SLOTS] != _slots(me)
    # Legacy meshes may already have a local assignment before first replay.
    return any(m and "blendity_key" not in m for m in me.materials)
