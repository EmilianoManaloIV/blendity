# SPDX-License-Identifier: GPL-2.0-or-later
"""Joined Blender probe. Called on the main thread in a disposable scene."""
from contextlib import contextmanager
import hashlib
import json
import math
import time
import uuid


def milliseconds():
    return time.time_ns() // 1_000_000


def local_state(obj):
    state = dict(name=obj.name, uid=obj.session_uid, location=list(obj.location),
                 nonce=obj["local_nonce"], linked=obj.get("blendity_id"))
    return hashlib.sha256(json.dumps(state, sort_keys=True, allow_nan=False).encode()).hexdigest()


def color(box):
    # A linked, textured or mixed input cannot be read as a constant swatch.
    if len(box.material_slots) != 1:
        return
    material = box.material_slots[0].material
    if not material or not material.node_tree:
        return
    outputs = [n for n in material.node_tree.nodes
               if n.type == "OUTPUT_MATERIAL" and n.is_active_output]
    if len(outputs) != 1:
        return
    links = outputs[0].inputs["Surface"].links
    if len(links) != 1 or links[0].from_node.type != "BSDF_PRINCIPLED":
        return
    shader = links[0].from_node
    socket = shader.inputs["Base Color"]
    if not socket.is_linked and not shader.mute:
        return list(socket.default_value)[:3]


def lamp(applier, obj, native):
    data = obj.data
    native.update(energy=data.energy, light_type=data.type, light_color=list(data.color))
    if data.type != "POINT":
        return
    if data.session_uid in getattr(applier, "photometry_ids", ()):
        # ll125_emitters.cpp assumes candela. photometry.py normalizes the
        # campaign's white, untinted unit RGB point source with peak = 1.
        if native["light_color"] == [1, 1, 1]:
            native["inverse"] = "white candela = W * 683 / (4 pi)"
            return data.energy * 683 / (4 * math.pi)
        return
    # Blender does not store the legacy attenuation radius in the datablock.
    # As in snapshot.py, use only the receiver's range metadata for the factor.
    radius = applier.lights.get(int(obj["blendity_id"]), {}).get("range")
    native["legacy_range"] = radius
    if type(radius) in (int, float) and math.isfinite(radius) and radius > 1:
        native["inverse"] = "legacy = W / (4 pi^2 (1 - 1/range)^2)"
        return data.energy / (4 * math.pi**2 * (1 - 1 / radius)**2)


def geometry(box, measured, native):
    mesh = box.data
    native.update(world=list(box.matrix_world.translation), mesh_name=mesh.name,
                  layers=[layer.name for layer in mesh.uv_layers],
                  loops=[loop.vertex_index for loop in mesh.loops])
    measured.update(x=abs(native["world"][0]), box_id=str(box["blendity_id"]),
                    positions=[list(v.co) for v in mesh.vertices])
    layer = mesh.uv_layers.get("Blendity UV2")
    if layer is not None and len(layer.uv) == len(mesh.loops) and len(layer.uv):
        measured["uv2"] = [list(item.vector) for item in layer.uv]
    elif layer is None and len(mesh.uv_layers) < 2:
        measured["uv2"] = []
    rgb = color(box)
    if rgb is not None:
        measured["rgb"] = rgb


def group(root, objects, measured, native):
    # Only the selector comes from the source. Read all matching native copies.
    try:
        target = json.loads((root / "source1.json").read_text(encoding="utf8"))["measurements"]["group_id"]
    except (OSError, ValueError, KeyError, TypeError):
        return
    matches = [g for obj in objects if "blendity_vg1" in obj
               for g in json.loads(obj["blendity_vg1"])["groups"] if str(g["group"]) == target]
    native["group_values"] = [g["enabled"] for g in matches]
    if matches and all(type(v) is bool and v == matches[0]["enabled"] for v in native["group_values"]):
        measured.update(group_id=str(matches[0]["group"]), enabled=matches[0]["enabled"])


@contextmanager
def reading(native, key):
    # A deleted datablock or malformed property must not erase other probes.
    try:
        yield
    except (AttributeError, IndexError, KeyError, ReferenceError, TypeError, ValueError) as exc:
        native.setdefault("errors", {})[key] = str(exc)


def live_objects(applier, native):
    named = {}
    for oid, obj in applier.objects.items():
        with reading(native, f"object_{oid}"):
            if obj is not None:
                named[obj.name] = obj
    return named


class Observer:
    def __init__(self, bpy, root):
        self.bpy, self.root = bpy, root
        control = bpy.data.objects.new("LocalReadback", None)
        bpy.context.scene.collection.objects.link(control)
        control["local_nonce"] = uuid.uuid4().hex
        control.location = (1.25, 3.75, -8.5)
        self.control = control
        self.baseline = local_state(control)
        self.victim = None
        self.disconnects = []
        self.reconnects = []

    def capture(self, link, index, row):
        ctx = self.bpy.context
        ctx.view_layer.update()
        app = link.applier
        measured, native = {}, {}
        named = live_objects(app, native)
        objects = named.values()
        with reading(native, "box"):
            box = named["LL1130Box"]
            if box.type == "MESH":
                geometry(box, measured, native)
        with reading(native, "victim"):
            victim = named.get("LL1130Delete")
            if victim is not None:
                self.victim = measured["victim_id"] = str(victim["blendity_id"])
            elif index == 5 and self.victim and not any(
                    str(obj.get("blendity_id")) == self.victim or obj.name == "LL1130Delete"
                    for obj in self.bpy.data.objects):
                measured["victim_id"] = None
        with reading(native, "light"):
            light = named.get("LL1130Light")
            if light and light.type == "LIGHT":
                value = lamp(app, light, native)
                if value is not None:
                    measured["intensity"] = value
        with reading(native, "camera"):
            camera = named.get("LL1130Camera")
            if camera and camera.type == "CAMERA" and camera.data.type == "PERSP":
                native["angle_y"] = camera.data.angle_y
                measured["fov"] = math.degrees(native["angle_y"])
        with reading(native, "group"):
            group(self.root, objects, measured, native)
        native.update(local_before=self.baseline, messages=link.messages)
        with reading(native, "local"):
            control = ctx.scene.objects.get(self.control.name)
            if control == self.control and local_state(control) == self.baseline:
                row["local"] = local_state(control)
        row.update(measurements=measured, native=native, seq=link.messages,
                   peer=app.binding.get("peer"), binding=app.binding.get("scene"),
                   project=str(self.root.resolve()), profile=ctx.scene.render.engine,
                   disconnects=list(self.disconnects), reconnects=list(self.reconnects),
                   ms=milliseconds())
        # Reject a whole field on a nonfinite component. Preserve other fields
        # even if the older probe duplicated the bad value in a diagnostic.
        for fields in (measured, native, row):
            for key in list(fields):
                with reading(native, "json_" + key):
                    value = fields.pop(key)
                    json.dumps(value, allow_nan=False)
                    fields[key] = value
        path = self.root / f"blender{index}.json"
        temp = path.with_suffix(".tmp")
        temp.write_text(json.dumps(row, allow_nan=False), encoding="utf8")
        temp.replace(path)
