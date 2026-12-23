# SPDX-License-Identifier: GPL-2.0-or-later
"""Blender-side mesh attributes. Called on the main thread by the scoped receiver."""
import hashlib
import json

import numpy as np

UV2_NAME = "Blendity UV2"
_SOURCE = "blendity_mesh_source_125"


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


def _rig(obj):
    keys = obj.data.shape_keys
    # Include in-place sculpt edits without persisting the key coordinates.
    names = []
    if keys:
        for key in keys.key_blocks:
            co = np.empty(3 * len(key.data), np.float32)
            key.data.foreach_get("co", co)
            names.append((key.name, hashlib.sha256(co).hexdigest()))
    arms = [(m.name, m.object.name if m.object else None) for m in obj.modifiers if m.type == "ARMATURE"]
    return json.dumps([names, arms]) if names or arms else ""


def remember(obj, msg, att):
    """Mark only a successfully applied mesh. Custom properties survive offline reopen."""
    obj.data[_SOURCE] = _source(msg, att)
    obj.data[_RIG] = _rig(obj)
    remember_materials(obj)


def preserve_existing(obj, msg, att):
    """Keep linked data and local rig edits. Caller resolves object ownership first."""
    me = obj.data
    if me is None:
        return False
    if me.library or me.users > 1 or me.is_editmode:
        return True
    if me.get(_SOURCE) == _source(msg, att):
        return True
    # New or renamed local keys and armature relationships take priority.
    return me.get(_RIG, "") != _rig(obj) or preserve_materials(obj)


def preserve_deform(obj):
    """A positions packet must never edit every user of a linked instance."""
    me = obj.data
    return bool(me.library or me.users > 1 or me.is_editmode or me.shape_keys
                or me.get(_RIG, "") != _rig(obj))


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
