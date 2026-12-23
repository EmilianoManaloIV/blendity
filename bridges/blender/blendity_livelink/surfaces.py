# SPDX-License-Identifier: GPL-2.0-or-later
"""Live Link surface v1. Stage data only until an explicit main-thread preview."""
from contextlib import contextmanager
from copy import deepcopy
import math

_COLORS = {"BaseColor", "Emission", "DetailColor"}
_NORMALS = {"Normal", "DetailNormal"}
_SCALARS = {"Metallic", "Roughness", "Occlusion", "Opacity", "DetailMask", "Height", "SeamA", "SeamB"}
_FIELDS = {"version", "model", "alpha", "opacity", "cutoff", "double_sided", "maps",
           "height_metres", "height_midlevel", "emission_strength", "procedural", "toon_bands", "constants"}
_MAP = {"component", "uv", "flip_green", "srgb", "scale", "offset", "radians"}


def _check(condition, reason):
    if not condition:
        raise ValueError(reason)


def _number(value, low=-3e38, high=3e38):
    return type(value) in (int, float) and low <= value <= high and math.isfinite(value)


def _integer(value, low, high):
    return type(value) is int and low <= value <= high


def _validate_map(name, m):
    _check(isinstance(m, dict) and m.keys() <= _MAP, "Invalid map fields")
    _check(m.get("srgb", name in _COLORS) is (name in _COLORS), "Incorrect map color space")
    _check(_integer(m.get("component", 0), 0, 3 if name in _SCALARS else 0), "Invalid packed channel")
    _check(_integer(m.get("uv", 0), 0, 1), "Invalid UV index")
    flip = m.get("flip_green", False)
    _check(type(flip) is bool and (not flip or name in _NORMALS), "Invalid tangent sign")
    for key in ("scale", "offset"):
        pair = m.get(key, (0, 0))
        _check(isinstance(pair, (list, tuple)) and len(pair) == 2 and all(map(_number, pair)), key)
    _check(_number(m.get("radians", 0)), "Invalid UV rotation")


def validate(spec):
    _check(isinstance(spec, dict) and spec.keys() <= _FIELDS and
           _integer(spec.get("version"), 1, 1), "Unsupported surface descriptor")
    _check(spec.get("model", "principled") in ("principled", "unlit", "toon"), "Unknown model")
    _check(spec.get("alpha", "Opaque") in ("Opaque", "Mask", "Blend"), "Unknown alpha mode")
    _check(_integer(spec.get("toon_bands", 3), 2, 256), "Invalid toon bands")
    for key in ("opacity", "cutoff", "height_midlevel"):
        _check(_number(spec.get(key, 1), 0, 1), key)
    for key in ("double_sided", "procedural"):
        _check(type(spec.get(key, False)) is bool, key)
    _check(_number(spec.get("emission_strength", 1), 0), "Invalid emission")
    _check(_number(spec.get("height_metres", 0)), "Invalid displacement")
    maps = spec.get("maps", {})
    _check(isinstance(maps, dict) and maps.keys() <= _COLORS | _NORMALS | _SCALARS, "Unknown map")
    if spec.get("procedural"):
        _check("BaseColor" in maps, "Bake procedural BaseColor before preview")
    constants = spec.get("constants", {})
    _check(isinstance(constants, dict) and constants.keys() <= _COLORS | _SCALARS | _NORMALS,
           "Unknown constant")
    for name, rgba in constants.items():
        _check(name not in maps and isinstance(rgba, (list, tuple)) and len(rgba) == 4 and
               all(_integer(k, 0, 255) for k in rgba), "Expected unbound RGBA8 constant")
    for name, m in maps.items():
        _validate_map(name, m)


def _linear(byte):
    x = byte / 255
    return x / 12.92 if x <= .04045 else ((x + .055) / 1.055) ** 2.4


def _constants(spec):
    values = {}
    for name, rgba in spec.get("constants", {}).items():
        if name in _COLORS:
            values[name] = (*map(_linear, rgba[:3]), rgba[3] / 255)
        elif name in _NORMALS:
            values[name] = tuple(k / 255 for k in rgba)
        elif name not in ("SeamA", "SeamB"):
            values[name] = rgba[0] / 255
    return values


class _Graph:
    def __init__(self, tree):
        self.tree = tree
        tree.nodes.clear()
        self.rows = {}

    def node(self, kind, label, column):
        n = self.tree.nodes.new("ShaderNode" + kind)
        n.label = label
        row = self.rows.get(column, 0)
        n.location = (column * 280, -row * 520)
        self.rows[column] = row + 1
        return n

    def put(self, socket, value):
        if isinstance(value, (tuple, float, int)):
            socket.default_value = value
        else:
            self.tree.links.new(value, socket)

    def math(self, op, x, y, column=5):
        n = self.node("Math", op, column)
        n.operation = op
        self.put(n.inputs[0], x)
        self.put(n.inputs[1], y)
        return n.outputs[0]

    def mix(self, x, y, factor, mode="MIX", column=6):
        if isinstance(y, (int, float)):
            y = (y, y, y, 1)
        n = self.node("MixRGB", mode, column)
        n.blend_type = mode
        for index, value in enumerate((factor, x, y)):
            self.put(n.inputs[index], value)
        return n.outputs[0]

    def vector(self, op, x, y, column):
        n = self.node("VectorMath", op, column)
        n.operation = op
        self.put(n.inputs[0], x)
        if y is not None:
            self.put(n.inputs["Scale" if op == "SCALE" else 1], y)
        return n.outputs[0]

    def sample(self, name, image, m, uv):
        coord = self.node("UVMap", uv, 0)
        coord.uv_map = uv
        mapping = self.node("Mapping", name, 1)
        mapping.vector_type = "POINT"
        self.put(mapping.inputs["Vector"], coord.outputs[0])
        self.put(mapping.inputs["Scale"], (*m.get("scale", (1, 1)), 1))
        self.put(mapping.inputs["Location"], (*m.get("offset", (0, 0)), 0))
        self.put(mapping.inputs["Rotation"], (0, 0, m.get("radians", 0)))
        tex = self.node("TexImage", name, 2)
        tex.image = image
        tex.extension = "REPEAT"
        self.put(tex.inputs["Vector"], mapping.outputs[0])
        rgb, alpha = tex.outputs["Color"], tex.outputs["Alpha"]
        if name in _COLORS:
            return rgb, alpha
        if name in _NORMALS:
            if m.get("flip_green"):
                # Difference from green leaves red and blue intact on normalized inputs.
                rgb = self.mix(rgb, (0, 1, 0, 1), 1, "DIFFERENCE", 3)
            normal = self.node("NormalMap", name, 4)
            normal.uv_map = uv
            self.put(normal.inputs["Color"], rgb)
            return normal.outputs[0], alpha
        component = m.get("component", 0)
        if component == 3:
            return alpha, alpha
        split = self.node("SeparateColor", name, 3)
        self.put(split.inputs[0], rgb)
        return split.outputs[component], alpha

    def alpha(self, spec, base_alpha, opacity):
        mode = spec.get("alpha", "Opaque")
        if mode == "Opaque":
            return 1
        value = self.math("MULTIPLY", base_alpha, opacity)
        value = self.math("MULTIPLY", value, spec.get("opacity", 1), 6)
        if mode == "Mask":
            below = self.math("LESS_THAN", value, spec.get("cutoff", .5), 7)
            return self.math("SUBTRACT", 1, below, 8)
        return value

    def shader(self, spec, values, alpha, warnings):
        model = spec.get("model", "principled")
        base = values.get("BaseColor", (1, 1, 1, 1))
        normal = values.get("Normal")
        mask = values.get("DetailMask", 0)
        if "DetailColor" in values:
            base = self.mix(base, values["DetailColor"], mask, "MULTIPLY")
        if "DetailNormal" in values:
            geo = self.node("NewGeometry", "Surface", 5)
            flat = geo.outputs["Normal"]
            # Add the masked deviation from flat after transforming each tangent frame.
            delta = self.vector("SUBTRACT", values["DetailNormal"], flat, 6)
            scaled = self.vector("SCALE", delta, mask, 7)
            combined = self.vector("ADD", normal if normal is not None else flat, scaled, 8)
            normal = self.vector("NORMALIZE", combined, None, 9)
        if "Occlusion" in values:
            base = self.mix(base, values["Occlusion"], 1, "MULTIPLY", 7)
            warnings.append("Occlusion multiplies base color in preview.")
        if model == "toon":
            facing = self.node("LayerWeight", "View bands", 8)
            if normal is not None:
                self.put(facing.inputs["Normal"], normal)
            band = self.math("SNAP", facing.outputs["Facing"], 1 / spec.get("toon_bands", 3), 9)
            base = self.mix(base, band, .65, "MULTIPLY", 10)
            warnings.append("Toon uses view bands. Bake light-dependent shading for exact color.")
        if model == "unlit":
            # Transparent cutouts and independent emission without a reflective lobe.
            emission = self.node("Emission", "Unlit", 12)
            color = base
            if "Emission" in values:
                gain = self.node("VectorMath", "Emission gain", 10)
                gain.operation = "SCALE"
                source = values["Emission"]
                self.put(gain.inputs[0], source[:3] if isinstance(source, tuple) else source)
                self.put(gain.inputs["Scale"], spec.get("emission_strength", 1))
                color = self.mix(base, gain.outputs[0], 1, "ADD", 11)
            self.put(emission.inputs["Color"], color)
            transparent = self.node("BsdfTransparent", "Cutout", 12)
            mix = self.node("MixShader", "Alpha", 13)
            for i, value in enumerate((alpha, transparent.outputs[0], emission.outputs[0])):
                self.put(mix.inputs[i], value)

            return mix.outputs[0]
        shader = self.node("BsdfPrincipled", model, 12)
        inputs = shader.inputs
        self.put(inputs["Base Color"], base)
        self.put(inputs["Alpha"], alpha)
        self.put(inputs["Roughness"], 128 / 255)
        for name in ("Metallic", "Roughness"):
            if name in values:
                self.put(inputs[name], values[name])
        if normal is not None:
            self.put(inputs["Normal"], normal)
        if "Emission" in values:
            self.put(inputs["Emission Color"], values["Emission"])
            self.put(inputs["Emission Strength"], spec.get("emission_strength", 1))
        return shader.outputs[0]

def _prepare(spec, images, uv_names):
    validate(spec)
    maps = spec.get("maps", {})
    _check(images.keys() == maps.keys(), "Resolve all surface images before preview")
    warnings = []
    for name, m in maps.items():
        index = m.get("uv", 0)
        _check(index < len(uv_names) and uv_names[index], f"Missing UV{index} for {name}")
        image = images[name]
        space = "sRGB" if name in _COLORS else "Non-Color"
        _check(image.colorspace_settings.name == space, f"Supply separate {space} image for {name}")
        if name == "BaseColor" and spec.get("alpha", "Opaque") != "Opaque" and image.channels == 4:
            _check(image.alpha_mode in ("STRAIGHT", "CHANNEL_PACKED"), "Supply straight base alpha")
        if name in _SCALARS and image.channels == 4:
            _check(image.alpha_mode == "CHANNEL_PACKED", f"Supply CHANNEL_PACKED data for {name}")
        if m.get("component") == 3:
            _check(image.channels == 4, f"Missing alpha for {name}")
    if spec.get("procedural"):
        warnings.append("Procedural preview uses baked BaseColor. Rebake after edits.")
    if any(k in maps or spec.get("constants", {}).get(k, [0])[0] for k in ("SeamA", "SeamB")):
        warnings.append("Contact masks skipped. Bake neighbor blends into BaseColor.")
    channels = maps.keys() | spec.get("constants", {}).keys()
    if "DetailMask" not in channels and channels & {"DetailNormal", "DetailColor"}:
        warnings.append("Detail hidden. Supply DetailMask.")
    if spec.get("height_metres") and "Height" not in channels:
        warnings.append("Displacement skipped. Supply Height.")
    if spec.get("model") == "unlit" and channels & (_NORMALS | {"Metallic", "Roughness", "Height"}):
        warnings.append("Unlit skips lighting inputs. Use principled for lit relief.")
    return warnings


def build_material(spec, images, uv_names):
    """Return a fresh material and diagnostics. Caller owns the material."""
    warnings = _prepare(spec, images, uv_names)
    import bpy
    mat = bpy.data.materials.new("Blendity surface preview")
    try:
        if mat.node_tree is None:
            mat.use_nodes = True
        mat.use_backface_culling = not spec.get("double_sided", False)
        g = _Graph(mat.node_tree)
        values = _constants(spec)
        base_alpha = values.get("BaseColor", (1, 1, 1, 1))[3]
        for name in sorted(values.keys() & _NORMALS):
            normal = g.node("NormalMap", name, 4)
            g.put(normal.inputs["Color"], values[name])
            values[name] = normal.outputs[0]
        for name, m in spec.get("maps", {}).items():
            if name in ("SeamA", "SeamB"):
                continue
            values[name], a = g.sample(name, images[name], m, uv_names[m.get("uv", 0)])
            if name == "BaseColor":
                base_alpha = a
        alpha = g.alpha(spec, base_alpha, values.get("Opacity", 1))
        out = g.node("OutputMaterial", "Preview", 14)
        g.put(out.inputs["Surface"], g.shader(spec, values, alpha, warnings))
        if "Height" in values and spec.get("height_metres") and spec.get("model") != "unlit":
            disp = g.node("Displacement", "Metres", 11)
            disp.space = "WORLD"
            g.put(disp.inputs["Height"], values["Height"])
            g.put(disp.inputs["Midlevel"], spec.get("height_midlevel", .5))
            g.put(disp.inputs["Scale"], spec["height_metres"])
            g.put(out.inputs["Displacement"], disp.outputs[0])
            warnings.append("Bump preview only. Enable true displacement on a subdivided Cycles copy.")
        return mat, warnings
    except Exception:
        bpy.data.materials.remove(mat)
        raise


@contextmanager
def preview(obj, index, material):
    """Temporary object override. Never write through to the shared mesh."""
    _check(obj.mode == "OBJECT" and _integer(index, 0, len(obj.material_slots) - 1), "Invalid preview slot")
    slot = obj.material_slots[index]
    link, original = slot.link, slot.material
    slot.link = "OBJECT"
    try:
        slot.material = material
    except Exception:
        slot.link = link
        raise
    try:
        yield material
    finally:
        if slot.link == "OBJECT" and slot.material == material:
            slot.material = original if link == "OBJECT" else None
            slot.link = link


def receive(applier, msg, att):
    """Dispatcher verifies session. No file paths, image loads or scene edits here."""
    envelope = msg
    revision = msg.get("revision", 0)
    if isinstance(revision, str) and revision.isascii() and revision.isdecimal() and len(revision) <= 20:
        revision = int(revision)
    _check(_integer(revision, 0, 2**64 - 1), "Invalid surface revision")
    msg = msg.get("body", msg)
    _check(isinstance(msg, dict), "Invalid surface body")
    spec, keys, key = msg.get("surface"), msg.get("textures", {}), msg.get("key")
    validate(spec)
    _check(not att and _integer(key, 0, 2**64 - 1), "Invalid material key or attachment")
    _check(isinstance(keys, dict) and keys.keys() == spec.get("maps", {}).keys() and
           all(_integer(k, 0, 2**64 - 1) for k in keys.values()), "Invalid texture references")
    if "owner" in envelope:
        oid = int(envelope["owner"])
        obj = applier._get(oid)
        _check(obj is not None and obj.type == "MESH" and key in applier.slots.get(oid, ()),
               "Surface has no matching receiver slot")
        _check(envelope.get("key", key) == key and envelope.get("id", oid) == oid,
               "Mismatched material identity")
        _check(all(ref in applier.textures for ref in keys.values()), "Missing texture for preview")
        _prepare(spec, {name: applier.textures[ref] for name, ref in keys.items()},
                 [uv.name for uv in obj.data.uv_layers])
    if getattr(applier, "surface_binding125", None) != getattr(applier, "binding", {}):
        reset125(applier)
    _check(key in applier.surfaces125 or len(applier.surfaces125) < 4096, "Preview cache full")
    prior = applier.surfaces125.get(key)
    if prior and prior[2] and revision <= prior[2]:
        _check(prior == (spec, keys, revision), "Stale material revision")
        return
    applier.surfaces125[key] = deepcopy(spec), keys.copy(), revision
    applier.status125 = "Material staged for preview"


def reset125(applier):
    applier.surfaces125 = {}
    applier.surface_binding125 = getattr(applier, "binding", {}).copy()


LL125_HANDLERS = {"materials": (1, receive)}


@contextmanager
def staged_preview(applier, oid, slot):
    """Explicit caller chooses a receiver object and slot for capture."""
    obj = applier._get(oid)
    keys = applier.slots.get(oid, ())
    _check(obj is not None and _integer(slot, 0, len(keys) - 1), "Missing preview target")
    _check(not obj.library and len(obj.users_collection) == 1 and obj.users_collection[0] == applier.collection,
           "Target outside receiver collection")
    _check(applier.binding and getattr(applier, "surface_binding125", None) == applier.binding,
           "Stale surface session")
    spec, refs, _ = applier.surfaces125[keys[slot]]
    images = {name: applier.textures[key] for name, key in refs.items()}
    material, warnings = build_material(spec, images, [uv.name for uv in obj.data.uv_layers])
    try:
        with preview(obj, slot, material):
            yield warnings
    finally:
        if not material.users:
            import bpy
            bpy.data.materials.remove(material)
