# SPDX-License-Identifier: GPL-2.0-or-later
"""Send to Blendity (round 374, task 0351): this scene - or its selection - written as a Blendity snapshot, a folder
<name>.blendity-snapshot with <name>.glb (Blender's own glTF exporter: meshes, shape keys, armatures and skins,
actions, materials and textures) and snapshot.json, written last, with what glTF doesn't carry: each light and camera
in Live Link's own fields (docs/LIVELINK.md) and custom properties. Blendity's Live Link names an inbox in its
discovery file; a snapshot written there is imported within a second. The objects Live Link made from Blendity's
own scene are never sent back. Also used by blend_to_snapshot.py, which reads a .blend for Blendity's import."""
import json
import math
import os
import re
import uuid
from collections import Counter

import bpy

from . import discovery as _discovery

COLLECTION = "Blendity Live Link"  # (apply.py's: Blendity's own objects, never sent back)
_LIGHT_TYPES = {"SUN": "directional", "POINT": "point", "SPOT": "spot", "AREA": "area"}


def _from_live_link(obj):
    col = bpy.data.collections.get(COLLECTION)
    while obj is not None:
        if any(key in obj for key in ("blendity_preview_owner", "blendity_id", "blendity_owner126",
                                      "blendity_mesh_binding_126", "blendity_source127")):
            return True
        if obj.type == "MESH" and ("blendity_mesh_binding_126" in obj.data or "blendity_asset126" in obj.data):
            return True
        if any(c.get("blendity_mirror") for c in obj.users_collection) or (col and obj.name in col.all_objects):
            return True
        obj = obj.parent
    return False


_REFERENCE = "_blendity_reference127"


def _identity(block, counts):
    token = block.get(_REFERENCE)
    if token is None:
        token = uuid.uuid4().hex
        block[_REFERENCE] = token
        counts[token] += 1
    if not isinstance(token, str) or not re.fullmatch("[0-9a-f]{32}", token) or counts[token] != 1:
        raise ValueError("Ambiguous Blender reference identity")
    return token


def _matrix(matrix, scale):
    # Same proper rotation as _position. Conjugate the complete affine matrix
    # so reflected and sheared ancestors survive without a TRS decomposition.
    axes = (0, 2, 1, 3)
    signs = (1, 1, -1, 1)
    return [matrix[axes[r]][axes[c]] * signs[r] * signs[c]
             * (scale if c == 3 and r < 3 else 1) for c in range(4) for r in range(4)]

def _evaluated(obj, graph, scale, limit):
    evaluated = obj.evaluated_get(graph)
    world = _matrix(evaluated.matrix_world, scale)
    mesh = evaluated.to_mesh()
    if mesh is None:
        raise ValueError("No evaluated mesh")
    try:
        mesh.calc_loop_triangles()
        # Even 0.0 and 0 need four and two bytes per value with separators.
        # Avoid expanding an already oversized mesh into Python lists.
        if 12 * len(mesh.vertices) + 6 * len(mesh.loop_triangles) > limit:
            raise ValueError("Evaluated mesh exceeds the reference document budget")
        positions = [value * scale for v in mesh.vertices for value in _position(v.co)]
        triangles = [index for face in mesh.loop_triangles for index in face.vertices]
        if not triangles or not all(map(math.isfinite, world)) or not all(map(math.isfinite, positions)):
            raise ValueError("Missing or invalid evaluated geometry")
        return dict(world=world, positions=positions, triangles=triangles)
    finally:
        evaluated.to_mesh_clear()


def reference_rows(context, limit=8 << 20, tracked=None):
    """Partial inventory for an opted-in paired scene. Never infer deletion from omissions."""
    scene = context.scene
    graph = context.evaluated_depsgraph_get()
    units = scene.unit_settings
    scale = units.scale_length if units.system != "NONE" else 1.0
    # Blender copies custom properties on duplication. Leave ambiguous IDs
    # alone until provenance is known, including copies in unloaded scenes.
    counts = Counter(block[_REFERENCE] for group in (bpy.data.objects, bpy.data.meshes)
                     for block in group if isinstance(block.get(_REFERENCE), str))
    # The depsgraph iterator invalidates instance handles on the next step.
    # Retain only the original source, the outer placement and a matrix copy.
    collections = {}
    for inst in graph.object_instances:
        if not inst.is_instance or not inst.parent or inst.object.type != "MESH":
            continue
        root = inst.parent.original
        if root.instance_type == "COLLECTION" and not root.library and not root.override_library:
            child = inst.object.original
            if not _from_live_link(root) and not _from_live_link(child):
                collections.setdefault(root, []).append((child, inst.matrix_world.copy()))
    for root, children in collections.items():
        try:
            token = _identity(root, counts)
            world = _matrix(root.evaluated_get(graph).matrix_world, scale)
            if not all(map(math.isfinite, world)):
                continue
            parts = []
            remaining = limit
            for index, (child, matrix) in enumerate(children):
                row = _evaluated(child, graph, scale, remaining)
                remaining -= 4 * len(row["positions"]) + 2 * len(row["triangles"])
                row.update(name=root.name, object=token, component="part%d" % index,
                           group=token, groupCount=len(children), groupWorld=world,
                           world=_matrix(matrix, scale), asset="mesh_%s_%d" % (token, index),
                           layers=[layer.name for layer in scene.view_layers if root.name in layer.objects],
                           collections=[col.name for col in root.users_collection], visible=root.visible_get())
                parts.append(row)
        except (RuntimeError, ReferenceError, TypeError, ValueError):
            continue
        if tracked is not None and (token in tracked or len(tracked) < 65536):
            tracked[token] = (root, root.session_uid, token)
        yield from parts
    for obj in context.view_layer.objects:
        if obj.type != "MESH" or obj.mode != "OBJECT" or _from_live_link(obj):
            continue
        if any(block.library or block.override_library for block in (obj, obj.data)):
            continue
        try:
            row = _evaluated(obj, graph, scale, limit)
            placement = _identity(obj, counts)
            asset = _identity(obj.data, counts)
            # Object modifiers can give linked placements different evaluated shapes.
            row.update(name=obj.name, object=placement, component="mesh", asset="mesh_" + asset,
                       layers=[layer.name for layer in scene.view_layers if obj.name in layer.objects],
                       collections=[col.name for col in obj.users_collection], visible=obj.visible_get())
            if obj.modifiers:
                row["asset"] += "_" + placement
        except (RuntimeError, ReferenceError, TypeError, ValueError):
            continue
        if tracked is not None and (placement in tracked or len(tracked) < 65536):
            tracked[placement] = (obj, obj.session_uid, row["asset"])
        yield row


def light_fields(obj):
    """A Blender light in Live Link's fields - apply.light_energy turned around: a sun's irradiance is pi x intensity;
    a point or spot gives 4 pi^2 x intensity x f at range 10 (f = 0.81, Unity's curve); an area light pi^2 x intensity
    x its area."""
    light = obj.data
    kind = _LIGHT_TYPES.get(light.type, "point")
    e = float(light.energy)
    out = {"type": kind, "color": [light.color[0], light.color[1], light.color[2]], "range": 10.0}
    if kind == "directional":
        out["intensity"] = e / math.pi
    elif kind == "area":
        w = float(light.size)
        h = float(light.size_y) if light.shape in ("RECTANGLE", "ELLIPSE") else w
        disc = light.shape in ("DISK", "ELLIPSE")
        area = math.pi * (0.5 * math.sqrt(w * h)) ** 2 if disc else w * h
        out.update(intensity=e / max(math.pi * math.pi * area * abs(obj.scale.x * obj.scale.y), 1e-9), area=[w, h], disc=disc)
    else:
        out["intensity"] = e / (4.0 * math.pi * math.pi * 0.81)
    if kind == "spot":
        outer = math.degrees(light.spot_size)
        out.update(spot_angle=outer, inner_spot_angle=outer * (1.0 - float(light.spot_blend)))
    return out


_SENSOR_FITS = {"AUTO": 0, "HORIZONTAL": 1, "VERTICAL": 2}


def camera_fields(cam):
    return {"near": cam.clip_start, "far": cam.clip_end, "orthographic": cam.type == "ORTHO", "ortho_size": cam.ortho_scale * 0.5,
            "physical": cam.type == "PERSP", "focal_length": cam.lens, "sensor": [cam.sensor_width, cam.sensor_height],
            "sensor_fit": _SENSOR_FITS.get(cam.sensor_fit, 0), "shift": [cam.shift_x, cam.shift_y], "fov": math.degrees(cam.angle_y)}


def _props(idb):
    """Custom properties of plain kinds (numbers, text, flags, short lists)."""
    out = {}
    for k in idb.keys():
        if k.startswith("_"):
            continue
        v = idb[k]
        if isinstance(v, (int, float, str, bool)):
            out[k] = v
        elif hasattr(v, "to_list"):
            out[k] = list(v.to_list())[:64]
    return out


def _path(obj):
    names = []
    while obj is not None:
        names.append(obj.name)
        obj = obj.parent
    return "/".join(reversed(names))


def inbox():
    """Blendity's inbox, from Live Link's discovery file ("" when Blendity isn't listening)."""
    return _discovery.read().get("inbox", "")


def write(folder, name, selected_only=False):
    """The snapshot written into `folder`/<name>.blendity-snapshot; its path. snapshot.json goes last (whole once there)."""
    out = os.path.join(folder, name + ".blendity-snapshot")
    os.makedirs(out, exist_ok=True)
    js = os.path.join(out, "snapshot.json")
    if os.path.exists(js):
        os.remove(js)
    objs = [o for o in (bpy.context.selected_objects if selected_only else bpy.context.scene.objects) if not _from_live_link(o)]
    sending = set(objs)
    layer = bpy.context.view_layer
    was = {o for o in layer.objects if o.select_get()}
    # Modifiers applied unless a mesh has shape keys (glTF's exporter would drop its keys): review 374.
    keys = any(o.type == "MESH" and o.data.shape_keys is not None for o in objs)
    model = name + ".glb"
    try:
        for o in layer.objects:  # (Blendity's own objects left out of the file too; no operator: works in -b)
            o.select_set(o in sending)
        bpy.ops.export_scene.gltf(filepath=os.path.join(out, model), export_format="GLB", use_selection=True, export_extras=True,
                                  export_cameras=True, export_lights=True, export_animations=True, export_skins=True, export_morph=True,
                                  export_apply=not keys, export_yup=True)
    finally:  # (the user's selection as it was)
        for o in layer.objects:
            o.select_set(o in was)
    objects = []
    for o in objs:
        e = {"name": o.name, "path": _path(o)}
        if o.type == "LIGHT":
            e["light"] = light_fields(o)
        if o.type == "CAMERA":
            e["camera"] = camera_fields(o.data)
        props = _props(o)
        if props:
            e["props"] = props
        if len(e) > 2:
            objects.append(e)
    snap = {"snapshot": 1, "source": "Blender %d.%d" % bpy.app.version[:2], "name": name, "model": model, "objects": objects}
    with open(js + ".tmp", "w", encoding="utf-8") as f:
        json.dump(snap, f, indent=1)
    os.replace(js + ".tmp", js)
    return out

# Negotiated return edits are separate from the file exporter. Only the receiver
# can bind a field, after applying the authoritative snapshot for that revision.
def reset125(applier):
    applier.return_edit = None
    applier.transform_bases = {}
    applier.pending_transform = None


def _counter(value):
    if (not isinstance(value, str) or not 1 <= len(value) <= 20 or not value.isascii()
            or not value.isdecimal() or value.startswith("0") or int(value) >= 2**64):
        raise ValueError("Expected a positive uint64 string")
    return value


def _position(v):
    return [v[0], v[2], -v[1]]


def _transform(obj):
    if obj.rotation_mode != "QUATERNION" or obj.constraints:
        raise ValueError("Return requires an unconstrained quaternion transform")
    q = obj.rotation_quaternion
    sx, sy, sz = obj.scale
    if obj.type in ("CAMERA", "LIGHT"):
        from .apply import FIX
        q = q @ FIX.inverted()
    else:
        sy, sz = sz, sy
    if not all((sx, sy, sz)) or abs(sum(c*c for c in (q.x, q.y, q.z, q.w)) - 1) > .0001:
        raise ValueError("Invalid return scale or quaternion")
    return _position(obj.location) + [q.x, q.z, -q.y, q.w, sx, sy, sz]


def _mesh(data):
    if (data.shape_keys or len(data.vertices) > 4096 or len(data.edges) > 12288
            or len(data.loops) > 24576 or not data.polygons):
        raise ValueError("Return requires a small static triangle mesh")
    faces = tuple(tuple(p.vertices) for p in data.polygons)
    if any(len(f) != 3 for f in faces):
        raise ValueError("Return requires triangles")
    topology = (len(data.vertices), tuple(tuple(e.vertices) for e in data.edges), faces)
    return topology, {"positions": [_position(v.co) for v in data.vertices], "triangles": faces}


def _material(applier, oid, data):
    if len(data.materials) != 1:
        raise ValueError("Return requires one material")
    mat = data.materials[0]
    if mat is None or "blendity_key" not in mat or mat.users != 1 or mat.library or mat.animation_data:
        raise ValueError("Return requires a local single-user material")
    key = int(mat["blendity_key"])
    if applier.slots.get(oid) != [key] or applier._material(key) != mat:
        raise ValueError("Material differs from the imported slot")
    tree = mat.node_tree
    if not tree or tree.animation_data or len(tree.nodes) != 2:
        raise ValueError("Return requires a simple Principled material")
    shader = next((n for n in tree.nodes if n.type == "BSDF_PRINCIPLED"), None)
    if shader is None or not shader.outputs["BSDF"].is_linked or any(i.is_linked for i in shader.inputs):
        raise ValueError("Unsupported material inputs")
    inputs = shader.inputs
    rgba = list(inputs["Base Color"].default_value)[:3] + [inputs["Alpha"].default_value]
    return (key, mat.session_uid), {"baseColorFactor": rgba,
                             "metallicFactor": inputs["Metallic"].default_value,
                             "roughnessFactor": inputs["Roughness"].default_value}


def _capture(applier, oid, field):
    obj = applier._get(oid)
    if (obj is None or obj.mode != "OBJECT" or obj.library or obj.animation_data
            or applier.scene.objects.get(obj.name) != obj):
        raise ValueError("Missing or unsafe return object")
    if str(obj.get("blendity_id")) != str(oid) or applier.collection.objects.get(obj.name) != obj:
        raise ValueError("Object no longer managed")
    identity = (obj.session_uid, obj.type, obj.parent.session_uid if obj.parent else None)
    if field == "transform":
        value = _transform(obj)
    else:
        data = obj.data
        if data is None or data.users != 1 or data.library or data.animation_data:
            raise ValueError("Shared or unsupported return data")
        identity += (data.session_uid,)
        if field == "mesh" and obj.type == "MESH" and not obj.modifiers:
            topology, value = _mesh(data)
            identity += (topology,)
        elif field == "material" and obj.type == "MESH" and obj.material_slots[0].link == "DATA":
            uid, value = _material(applier, oid, data)
            identity += (uid,)
        elif field == "camera" and obj.type == "CAMERA" and data.type in ("PERSP", "ORTHO"):
            # apply_camera uses VERTICAL for FOV and AUTO for physical cameras.
            identity += (data.type, data.sensor_fit)
            value = camera_fields(data)
            fields = ["near", "far"]
            if data.type == "ORTHO":
                fields.append("ortho_size")
            elif data.sensor_fit == "AUTO":
                fields.extend(("focal_length", "sensor"))
            elif data.sensor_fit == "VERTICAL":
                fields.append("fov")
            else:
                raise ValueError("Unsupported camera fit")
            value = {key: value[key] for key in fields}
        elif field == "light" and obj.type == "LIGHT" and data.type in _LIGHT_TYPES:
            source = applier.lights[oid]
            if data.type == "AREA":
                if not obj.scale.x or not obj.scale.y:
                    raise ValueError("Degenerate area light")
                identity += (obj.scale.x, obj.scale.y)
            value = light_fields(obj)
            if value["type"] != source["type"]:
                raise ValueError("Light type changed")
            value.pop("range")
            if data.type in ("POINT", "SPOT"):
                radius = float(source.get("range", 10.0))
                if not math.isfinite(radius) or radius <= 1:
                    raise ValueError("Unsupported light range")
                value["intensity"] *= 0.81 / (1 - 1 / radius)**2
        else:
            raise ValueError("Unsupported return field")
    encoded = json.dumps(value, allow_nan=False, separators=(",", ":"), sort_keys=True)
    if len(encoded) > 512 * 1024:
        raise ValueError("Return value too large")
    return identity, encoded


def _bind(applier, msg, binding):
    import re
    target = msg["target"]
    if (not isinstance(target, str) or not re.fullmatch(r"v1(?:/[A-Za-z0-9_-]{1,128}){4}", target)
            or target.split("/")[1] != msg["scene"]):
        raise ValueError("Invalid return target")
    oid = msg["id"]
    if type(oid) is not int or not 0 < oid < 2**64:
        raise ValueError("Invalid managed object ID")
    # A copied ID after reopening has no trusted original. Never use collection order.
    objects = applier.collection.objects
    if len(objects) > 10000 or sum(str(o.get("blendity_id")) == str(oid) for o in objects.values()) != 1:
        raise ValueError("Ambiguous or oversized return scope")
    field = msg["field"]
    sequence = _counter(msg["sequence"])
    base = _counter(msg["base"])
    identity, value = _capture(applier, oid, field)
    applier.return_edit = dict(imports=applier.counts.copy(), binding=binding, oid=oid, target=target, field=field, base=base,
                               sequence=sequence, identity=identity, baseline=value, pending=None)


def _ack(applier, state, ack):
    if (state["pending"] is None or not isinstance(ack, dict) or ack.get("kind") != "ack"
            or type(ack.get("version")) is not int or ack["version"] != 1
            or (ack.get("origin"), ack.get("project")) != state["binding"][:2]
            or ack.get("sequence") != state["sequence"]):
        raise ValueError("Unmatched return acknowledgement")
    revision = _counter(ack["revision"])
    status = ack["status"]
    if status == "review":
        return
    if status != "applied" or int(revision) <= int(state["base"]) or int(state["sequence"]) == 2**64 - 1:
        reset125(applier)
        applier.status125 = "Return stopped. Refresh the source binding."
        return
    state.update(base=revision, sequence=str(int(state["sequence"]) + 1),
                 baseline=state["pending"], pending=None)


def _wire_edit(applier, msg):
    """Sender bases describe a source revision. Only a local action may propose a change."""
    if (not applier.binding or any(msg.get(k) != v for k, v in applier.binding.items())
            or msg.get("origin") != applier.binding["peer"] or msg.get("project") != applier.binding["scene"]
            or bpy.context.scene != applier.scene):
        raise ValueError("Stale edit binding")
    if not hasattr(applier, "transform_bases"):
        reset125(applier)
    sequence = _counter(msg["sequence"])
    if msg["t"] == "ll125_ack":
        pending = getattr(applier, "pending_transform", None)
        if not pending or pending[0] != sequence or msg.get("kind") != "ack":
            raise ValueError("Unmatched proposal acknowledgement")
        status = msg["status"]
        if status not in ("invalid", "disabled", "forbidden", "conflict", "review",
                          "rejected", "replay", "unchanged", "applied"):
            raise ValueError("Invalid proposal status")
        if status == "applied" and int(_counter(msg["revision"])) <= int(pending[2]):
            raise ValueError("Stale proposal revision")
        if status != "review":
            applier.pending_transform = None
            # Sender republishes bases with the next sequence after a commit.
            applier.transform_bases = {k: v for k, v in applier.transform_bases.items()
                                       if v["sequence"] != sequence}
        applier.status125 = "Transform proposal: " + str(status)
        return
    oid = int(_counter(msg["id"]))
    target = f'v1/{msg["scene"]}/object/{oid}/root'
    if msg.get("field") != "transform" or msg.get("target") != target:
        raise ValueError("Unsupported return target")
    base = _counter(msg["base"])
    prior = applier.transform_bases.get(oid)
    if prior and (int(prior["base"]) > int(base) or int(prior["sequence"]) > int(sequence)):
        raise ValueError("Stale transform base")
    if not prior and len(applier.transform_bases) >= 1024:
        raise ValueError("Return scope full")
    identity, value = _capture(applier, oid, "transform")
    source = json.loads(msg["value"])
    if (not isinstance(source, list) or len(source) != 10
            or any(type(x) not in (int, float) or not math.isfinite(x)
                   or not math.isclose(x, y, rel_tol=1e-5, abs_tol=1e-6)
                   for x, y in zip(source, json.loads(value)))):
        applier.transform_bases.pop(oid, None)
        raise ValueError("Transform differs from announced source")
    applier.transform_bases[oid] = dict(identity=identity, baseline=value, base=base,
                                        target=target, sequence=sequence)


def propose_transform(applier, session, obj):
    if (not applier.binding or session.binding != applier.binding or applier.scene != bpy.context.scene
            or applier.playing or bpy.context.mode != "OBJECT" or obj is None
            or getattr(applier, "pending_transform", None)):
        raise ValueError("Select an idle bound object in Object Mode")
    oid = int(obj.get("blendity_id", 0))
    state = getattr(applier, "transform_bases", {}).get(oid)
    if not state or applier._get(oid) != obj or sum(
            str(o.get("blendity_id")) == str(oid) for o in applier.collection.objects.values()) != 1:
        raise ValueError("Missing or ambiguous transform binding")
    identity, value = _capture(applier, oid, "transform")
    if identity != state["identity"] or value == state["baseline"]:
        raise ValueError("Object changed identity or has no local change")
    session.queue(dict(t="ll125_proposal", feature="edits", kind="proposal", project=applier.binding["scene"],
                       origin=applier.binding["peer"], sequence=state["sequence"],
                       changes=[dict(target=state["target"], base=state["base"], field="transform", value=value)]))
    applier.pending_transform = (state["sequence"], oid, state["base"])
    applier.status125 = "Transform proposal queued for review"


def receive(applier, msg, att=b""):
    if (not att and isinstance(msg, dict) and msg.get("t") in ("ll125_edit_base", "ll125_ack")
            and msg.get("feature") == "edits" and type(msg.get("v")) is int and msg["v"] == 1):
        return _wire_edit(applier, msg)
    if (att or not isinstance(msg, dict) or msg.get("t") not in ("edits", "ll125_edits") or msg.get("feature", "edits") != "edits"
            or type(msg.get("v")) is not int or msg["v"] != 1 or not applier.binding):
        return
    keys = ("peer", "scene", "session")
    binding = tuple(msg.get(k) for k in keys)
    if any(not isinstance(v, str) or not v or v != applier.binding.get(k) for k, v in zip(keys, binding)):
        return
    if bpy.context.scene != applier.scene:
        return
    if msg["t"] == "ll125_edits":
        body = msg.get("body")
        if not isinstance(body, dict) or msg.get("feature") != "edits":
            return
        msg = dict(body, scene=binding[1])
    state = getattr(applier, "return_edit", None)
    op = msg.get("op")
    if op != "ack" and (bpy.context.mode != "OBJECT" or applier.playing):
        return
    try:
        if op == "bind":
            if state and state["binding"] == binding and state["pending"] is not None:
                return
            reset125(applier)
            _bind(applier, msg, binding)
            return
        if not state or binding != state["binding"]:
            return
        if op == "ack":
            _ack(applier, state, msg["ack"])
            return
        if op != "poll" or state["pending"] is not None:
            return
        if applier.counts != state["imports"]:
            raise ValueError("Imported update requires a fresh return binding")
        identity, value = _capture(applier, state["oid"], state["field"])
        if identity != state["identity"]:
            raise ValueError("Return identity or topology changed")
        if value != state["baseline"]:
            state["pending"] = value
            change = {k: state[k] for k in ("target", "field", "base")}
            change["value"] = value
            return dict(kind="proposal", version=1, project=binding[1], origin=binding[0],
                        sequence=state["sequence"], changes=[change])
    except (AttributeError, IndexError, KeyError, ReferenceError, TypeError, ValueError, OverflowError) as exc:
        if op != "ack":
            reset125(applier)
        applier.status125 = "Return edits: " + str(exc)


LL125_HANDLERS = {"edits": (1, receive)}
