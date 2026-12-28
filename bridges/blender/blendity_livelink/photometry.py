# SPDX-License-Identifier: GPL-2.0-or-later
"""1079 photometry on 1115-owned objects. No image loads, probe bakes or renderer changes."""
import json
import math


def _require(condition, reason):
    if not condition:
        raise ValueError(reason)


def _number(value, low=0, high=3.4e38):
    _require(type(value) in (int, float) and low <= value <= high, "invalid light value")
    return value


def _enum(value, count):
    _require(type(value) is int and 0 <= value < count, "unknown lighting code")
    return value


def _id(value):
    if isinstance(value, str):
        _require(0 < len(value) <= 20 and value.isascii() and value.isdecimal(), "invalid ID")
        value = int(value)
    _require(type(value) is int and 0 < value < 2**64, "missing ID or revision")
    return value


def _vector(values, low=-3.4e38):
    _require(isinstance(values, (list, tuple)) and len(values) == 3, "expected triple")
    return tuple(_number(v, low) for v in values)


def _axes(values):
    # 1079 sends Blendity world axes, before the legacy glTF X mirror.
    x, y, z = _vector(values)
    return -x, -z, y


def _frame(row):
    forward, up = _axes(row["forward"]), _axes(row["up"])
    for a, b, expected in ((forward, forward, 1), (up, up, 1), (forward, up, 0)):
        _require(abs(sum(x*y for x, y in zip(a, b)) - expected) <= 1e-4, "invalid light orientation")
    return dict(position=_axes(row["position"]), forward=forward, up=up)


def _tint(t):
    # Match scene.cpp kelvin_to_rgb, including its extrapolation at the extremes.
    if not t:
        return (1, 1, 1)
    _number(t, 1000, 40000)
    if t <= 4000:
        x = -0.2661239e9/t**3 - 0.2343589e6/t**2 + 877.6956/t + 0.179910
    else:
        x = -3.0258469e9/t**3 + 2.1070379e6/t**2 + 222.6347/t + 0.240390
    if t <= 2222:
        y = -1.1063814*x**3 - 1.34811020*x*x + 2.18555832*x - 0.20219683
    elif t <= 4000:
        y = -0.9549476*x**3 - 1.37418593*x*x + 2.09137015*x - 0.16748867
    else:
        y = 3.0817580*x**3 - 5.87338670*x*x + 3.75112997*x - 0.37001483
    a, b = x/y, (1-x-y)/y
    rgb = (3.2406*a - 1.5372 - 0.4986*b, -0.9689*a + 1.8758 + 0.0415*b, 0.0557*a - 0.204 + 1.057*b)
    return tuple(max(c, 0)/max(rgb) for c in rgb)


def _eevee(engine):
    _require(engine in ("CYCLES", "BLENDER_EEVEE", "BLENDER_EEVEE_NEXT"), "use EEVEE or Cycles")
    return engine != "CYCLES"


def light_plan(row, engine):
    """White reference at 683 lm/W. Spot power is the unmasked sphere's power."""
    eevee = _eevee(engine)
    kind = _enum(row["kind"], 5)
    unit, assumed = _enum(row["unit"], 5), _enum(row["assumed_unit"], 5)
    _require(not (unit and assumed), "conflicting light units")
    unit = unit or assumed
    _require(unit in ((1,), (2, 3), (2,), (3, 4), (3, 4))[kind], "incompatible light unit")
    width, height, distance = (_number(row[key]) for key in ("width_m", "height_m", "range_m"))
    _require(min(width, height, distance) > 0, "invalid size or range")
    inner, outer = _number(row["inner_deg"]), _number(row["outer_deg"])
    _require(0 < outer < 180 and inner <= outer, "invalid cone")
    mode, shadows = _enum(row["mode"], 3), _enum(row["shadows"], 3)
    strength = _number(row["shadow_strength"], 0, 1)
    radius = _number(row["shadow_radius_m"])
    angle = _number(row["shadow_angle_deg"], 0, 90)
    area = width * height * (math.pi/4 if kind == 4 else 1)
    # Lambertian one-sided flux = pi * luminance * area. Lumens already include area.
    factor = 4*math.pi if unit == 2 else math.pi*area if unit == 4 else 1
    color = tuple(c*t for c, t in zip(_vector(row["color"], 0), _tint(_number(row["kelvin"]))))
    peak = max(1, *color)
    fields = dict(type=("SUN", "POINT", "SPOT", "AREA", "AREA")[kind],
                  energy=_number(_number(row["intensity"])*factor*peak/683),
                  color=tuple(c/peak for c in color), use_shadow=bool(shadows and strength))
    notes = ["approximate 683 lm/W white reference"]
    if assumed:
        notes.append("assumed " + ("", "lux", "candela", "lumen", "nit")[unit])
    if mode:
        notes.append("mixed/baked intent only, live preview without imported direct light")
    if shadows and 0 < strength < 1:
        notes.append("partial shadow strength approximated as full")
    if kind == 0:
        fields["angle"] = math.radians(angle if shadows == 2 else 0)
    else:
        if eevee:
            fields.update(use_custom_distance=True, cutoff_distance=distance)
            notes.append("EEVEE cutoff approximates range")
        else:
            fields["use_custom_distance"] = False
            notes.append("Cycles inverse square, range ignored")
    if kind in (1, 2):
        fields["shadow_soft_size"] = radius if shadows == 2 else 0
    if kind == 2:
        # Blender blends in the cosine of the half angle.
        size = math.radians(max(1, outer))
        fields.update(spot_size=size, spot_blend=1-(math.sin(math.radians(inner)/4)/math.sin(size/4))**2)
        if outer < 1:
            notes.append("spot widened to one degree")
    if kind >= 3:
        fields.update(shape="ELLIPSE" if kind == 4 else "RECTANGLE", size=width, size_y=height)
        if shadows == 1:
            notes.append("area shadows retain panel softness")
    return dict(**_frame(row), **fields, mode=mode, status=", ".join(notes))


def environment_plan(body):
    _require(_enum(body["mode"], 4) == 2, "non-HDRI environment uses legacy world")
    return dict(asset=_id(body["hdri_asset"]), strength=_number(body["strength"]),
                rotation_z=-math.radians(math.remainder(_number(body["rotation_deg"], -3.4e38), 360)))


def _boolean(value):
    _require(type(value) is bool, "invalid probe flag")
    return value


def _integer(value, low, high):
    _require(type(value) is int and low <= value <= high, "invalid probe setting")
    return value


def probe_plan(body, engine):
    kind = _enum(body["kind"], 2)
    size = _vector(body["size_m"], 0)
    _require(min(size) > 0, "empty probe")
    revision = _id(body["revision"])
    capture = body.get("capture")
    source = "configuration"
    if capture is not None:
        _require(isinstance(capture, dict) and capture.get("source") == "blendity"
                 and _id(capture["revision"]) == revision
                 and capture.get("format") == ("sh9_rgb", "cube_rgb")[kind], "stale or incompatible capture")
        source = capture["format"] + " ignored"
    remedy = ("recapture with EEVEE " + ("Volume", "Sphere")[kind] if _eevee(engine)
              else "use Cycles path tracing")
    plan = dict(**_frame(body), center=_axes(body["center"]), size=(size[0], size[2], size[1]),
                kind=("irradiance", "reflection")[kind], revision=str(revision),
                status=f"metadata only ({source}), {remedy}")
    if "global" in body:
        plan["global"] = _boolean(body["global"])
    if kind == 1:
        settings = {"projection": _boolean, "hdr": _boolean, "blend_m": _number, "intensity": _number,
                    "near_m": _number, "far_m": _number, "mode": lambda v: _enum(v, 3),
                    "importance": lambda v: _integer(v, -(2**31), 2**31 - 1),
                    "mask": lambda v: _integer(v, -(2**31), 2**31 - 1),
                    "resolution": lambda v: _integer(v, 1, 2**31 - 1)}
        plan.update((key, check(body[key])) for key, check in settings.items() if key in body)
        if "near_m" in plan and "far_m" in plan:
            _require(plan["near_m"] < plan["far_m"], "invalid probe clip range")
    return plan


def probe_group_plan(body, engine, revision):
    positions = body["positions"]
    _require(isinstance(positions, list), "invalid probe group positions")
    positions = [_axes(point) for point in positions]
    samples = body.get("sh", [])
    _require(isinstance(samples, list) and (not samples or len(samples) == len(positions)),
             "probe group sample count differs from positions")
    for row in samples:
        _require(isinstance(row, list) and len(row) == 27, "invalid probe group SH row")
        for value in row:
            _number(value, -3.4e38)
    settings = body.get("dering", {"mode": 0, "width": 4})
    _require(isinstance(settings, dict), "invalid probe group deringing")
    dering = dict(mode=_enum(settings["mode"], 3), width=_number(settings["width"], 3, 16))
    source = "source SH ignored" if samples else "placement only"
    remedy = "bake a local EEVEE Volume" if _eevee(engine) else "use Cycles path tracing"
    return dict(positions=positions, enabled=_boolean(body.get("enabled", True)), dering=dering,
                revision=str(revision), status=f"metadata only ({source}), {remedy}")


_PROBE_GROUP = "blendity_probe_group"
_PROBE_KEYS = (_PROBE_GROUP, "blendity_probe_irradiance", "blendity_probe_reflection")


def _protected_probe(obj):
    return (obj.get("blendity_override") or getattr(obj, "library", None)
            or getattr(obj, "override_library", None))


def clear_probe_metadata(obj):
    if not _protected_probe(obj):
        # A new sender has no removal history for saved probe owners.
        for key in _PROBE_KEYS:
            obj.pop(key, None)


def _apply_probe_group(obj, body, engine, revision):
    if "retire" in body:
        _require(body["retire"] is True and body.keys() == {"type", "retire"},
                 "invalid probe group retirement")
        obj.pop(_PROBE_GROUP, None)
        return "Retired probe group metadata"
    plan = probe_group_plan(body, engine, revision)
    obj[_PROBE_GROUP] = json.dumps(plan)
    return plan["status"]


_LIGHT = "blendity_photometry"
_WORLD = "blendity_hdri"
_FIELDS = ("type", "energy", "color", "use_shadow", "angle", "shadow_soft_size", "spot_size",
           "spot_blend", "shape", "size", "size_y", "use_custom_distance", "cutoff_distance",
           "normalize", "exposure", "use_temperature")


def _snapshot(data):
    return {key: tuple(data.color) if key == "color" else getattr(data, key)
            for key in _FIELDS if hasattr(data, key)}


def _editable(data):
    _require(data.users == 1 and not data.library and not data.animation_data
             and not data.get("blendity_override"), "shared, animated or overridden data preserved")


def _baseline(data):
    # Blender 5.2 reports use_nodes even on newly created lights. Record only
    # the small default graph. A more complex graph is necessarily authored.
    tree = getattr(data, "node_tree", None)
    graph = []
    if tree is not None:
        _require(not tree.animation_data and len(tree.nodes) <= 4 and len(tree.links) <= 4,
                 "authored light nodes preserved")
        for node in tree.nodes:
            _require(len(node.inputs) <= 16, "authored light nodes preserved")
            inputs = []
            for socket in node.inputs:
                value = getattr(socket, "default_value", None)
                if value is not None and not isinstance(value, (float, int, str)):
                    value = tuple(value)
                inputs.append(value)
            graph.append((node.name, node.type, node.mute, inputs))
        graph.append([(link.from_node.name, link.from_socket.identifier,
                       link.to_node.name, link.to_socket.identifier) for link in tree.links])
    return json.dumps([_snapshot(data), graph])


def mark_light(obj):
    """Record actual RNA values (including Blender float rounding) on a fresh link light."""
    obj.data[_LIGHT] = _baseline(obj.data)


def _check_light(obj):
    _editable(obj.data)
    _require(not obj.get("blendity_override"),
             "local light override preserved")
    baseline = obj.data.get(_LIGHT)
    if baseline is not None:
        _require(baseline == _baseline(obj.data), "local light edits preserved")
    return baseline


# The legacy callback has no applier parameter. Track only data identities for
# the active binding, never references to Blender objects across undo/load.
_converted = set()


def _identity(data):
    return getattr(data, "session_uid", id(data))


def legacy_light(obj, msg, apply_light):
    """1115 hook for the legacy message immediately preceding the extension."""
    try:
        if _check_light(obj) is None or _identity(obj.data) in _converted:
            return False
    except (ValueError, TypeError):
        return False
    apply_light(obj, msg)
    mark_light(obj)
    return True


def _write(obj, fields):
    # Changing type changes the RNA subclass. Reacquire from the object each time.
    for key, value in fields.items():
        setattr(obj.data, key, value)


def _panel_scale(obj):
    # A transform and its light can arrive in one timer tick. matrix_world
    # may still contain last frame's scale until Blender evaluates the scene.
    if not hasattr(obj, "matrix_basis"):
        return obj.matrix_world.to_scale()
    matrix = obj.matrix_basis
    for _ in range(256):
        _require(not obj.constraints, "constrained panel transform unsupported")
        parent = obj.parent
        if parent is None:
            return matrix.to_scale()
        _require(obj.parent_type == "OBJECT", "unsupported panel parenting")
        matrix = parent.matrix_basis @ obj.matrix_parent_inverse @ matrix
        obj = parent
    raise ValueError("panel hierarchy too deep")


def _apply_light(applier, owner, rows, engine):
    _require(isinstance(rows, list) and len(rows) <= 1, "multiple poses unsupported, previous light state retained")
    obj = applier._get(owner)
    _require(obj is not None and obj.type == "LIGHT", "missing managed light")
    _require(_check_light(obj) is not None, "unverified existing light preserved")
    fields = {"energy": 0.0}
    status = "disabled managed light"
    if rows:
        _enum(rows[0]["ordinal"], 1)
        plan = light_plan(rows[0], engine)
        fields = {key: plan[key] for key in _FIELDS if key in plan}
        status = plan["status"]
        # 1115 owns pose and parenting. 1079 dimensions already include world scale.
        if fields["type"] == "AREA":
            scale = _panel_scale(obj)
            for key, s in zip(("size", "size_y"), scale):
                _require(abs(s) > 1e-8, "collapsed light transform")
                fields[key] = _number(fields[key] / abs(s))
        if hasattr(obj.data, "normalize"):
            fields["normalize"] = True
    saved = _snapshot(obj.data)
    try:
        _write(obj, fields)
        mark_light(obj)
    except Exception:
        _write(obj, saved)
        raise
    identity = _identity(obj.data)
    _converted.add(identity)
    applier.photometry_ids.add(identity)
    return status


def _world_inputs(world):
    _editable(world)
    nodes = world.node_tree.nodes
    tree = world.node_tree
    env = nodes["BL Environment"]
    mapping = nodes["BL Mapping"].inputs["Rotation"]
    strength = nodes["BL Background"].inputs["Strength"]
    _require(env.image and not tree.animation_data and not mapping.is_linked and not strength.is_linked,
             "preserved authored world")
    return env.image, mapping, strength


def mark_world(world, asset_id):
    """Asset resolver calls once on a fresh managed HDRI graph with a verified image."""
    image, rotation, strength = _world_inputs(world)
    world[_WORLD] = json.dumps([_id(asset_id), image.name, tuple(rotation.default_value), strength.default_value])


_GRADIENT = "blendity_gradient"


def _gradient_state(world):
    tree = world.node_tree
    _require(not tree.animation_data and len(tree.nodes) == 11 and len(tree.links) == 11
             and tree.nodes["BL Output"].is_active_output and tree.nodes["BL Output"].target == "ALL",
             "edited world graph")
    ramp = tree.nodes["BL Ramp"].color_ramp
    nodes = [(node.name, node.type, node.mute, getattr(node, "operation", None),
              getattr(node, "use_clamp", None),
              [socket.default_value for socket in node.inputs if socket.type == "VALUE"])
             for node in tree.nodes]
    links = [(link.from_node.name, link.from_socket.identifier, link.to_node.name,
              link.to_socket.identifier, link.is_muted) for link in tree.links]
    return json.dumps([nodes, links, ramp.color_mode, ramp.interpolation,
                       [(e.position, tuple(e.color)) for e in ramp.elements]])


def preserve_gradient(world):
    if world is None or not world.get(_GRADIENT):
        return False
    if world.users > 1 or world.library or world.animation_data or world.get("blendity_override"):
        return True
    try:
        return world[_GRADIENT] != _gradient_state(world)
    except (AttributeError, KeyError, ValueError, TypeError):
        return True


def mark_gradient(world):
    if world.get("blendity_key") == "gradient|":
        world[_GRADIENT] = _gradient_state(world)
    else:
        world.pop(_GRADIENT, None)


def _apply_gradient(world, body):
    _require(world and world.get("blendity_look") and world.get("blendity_key") == "gradient|"
             and world.get(_GRADIENT) and not preserve_gradient(world), "missing or edited managed gradient")
    _editable(world)
    fields = json.loads(world["blendity_world"])
    _require(not fields.get("Sun Disc") and not fields.get("Horizon Band"), "unsupported gradient overlays")
    colors = [(*_vector(body[key], 0), 1) for key in ("ground", "equator", "sky")]
    power = _number(body["strength"])
    nodes = world.node_tree.nodes
    stops = nodes["BL Ramp"].color_ramp.elements
    strength = nodes["BL Background"].inputs["Strength"]
    old, previous = [tuple(stop.color) for stop in stops], strength.default_value
    try:
        strength.default_value = power
        for stop, color in zip(stops, colors, strict=True):
            stop.color = color
            _require(all(math.isclose(x, y, rel_tol=1e-6) for x, y in zip(stop.color, color)),
                     "gradient color outside Blender range")
        _require(math.isclose(strength.default_value, power, rel_tol=1e-6), "gradient strength outside Blender range")
        mark_gradient(world)
    except Exception:
        strength.default_value = previous
        for stop, color in zip(stops, old):
            stop.color = color
        raise
    return "Gradient preview, three linear colors with elevation falloff"


def _apply_world(world, body):
    mode = _enum(body["mode"], 4)
    _require(_number(body.get("reflection_intensity", 1)) == 1, "separate reflection intensity unsupported")
    if mode == 0:
        _require(body["hdri_asset"] == "0" and _number(body["rotation_deg"], -3.4e38) == 0,
                 "unsupported gradient asset or rotation")
        return _apply_gradient(world, body)
    if body.get("hdri_asset") == "0" and mode == 2:
        raise ValueError("HDRI metadata only, unresolved asset, retain legacy world orientation")
    plan = environment_plan(body)
    _require(world and world.get(_WORLD), "HDRI metadata only, resolve image on a managed world")
    image, rotation, strength = _world_inputs(world)
    old, power = tuple(rotation.default_value), strength.default_value
    _require(world[_WORLD] == json.dumps([plan["asset"], image.name, old, power]),
             "HDRI changed or overridden, preserve world")
    try:
        rotation.default_value = (*old[:2], plan["rotation_z"])
        strength.default_value = plan["strength"]
        mark_world(world, plan["asset"])
    except Exception:
        rotation.default_value, strength.default_value = old, power
        raise
    return "HDRI rotation and strength, separate reflection intensity unsupported"


def reset125(applier):
    _converted.difference_update(getattr(applier, "photometry_ids", ()))
    applier.photometry_ids = set()
    applier.photometry_revisions = {}


def _receive(applier, msg):
    engine = applier.scene.render.engine
    _eevee(engine)
    body = msg["body"]
    kind = body["type"]
    revision = _id(msg["revision"])
    owner = _id(msg["owner"]) if kind != "environment" else 0
    if not owner:
        _require(msg["owner"] == "0", "invalid world owner")
    if not hasattr(applier, "photometry_revisions"):
        reset125(applier)
    key = (msg["session"], msg["scene"], owner, kind)
    revisions = applier.photometry_revisions
    _require(revision > revisions.get(key, 0), "stale lighting revision")
    if kind == "lights":
        status = _apply_light(applier, owner, body["lights"], engine)
        # Converted power and dimensions are imported changes too. Do not
        # report them back as local edits on the next poll.
        grant = getattr(applier, "return_edit", None)
        if grant and grant["oid"] == owner and grant["field"] == "light":
            applier.return_edit = None
    elif kind == "environment":
        status = _apply_world(applier.scene.world, body)
    elif kind == "probe_group":
        obj = applier._get(owner)
        _require(obj is not None and not _protected_probe(obj), "missing or overridden probe group")
        status = _apply_probe_group(obj, body, engine, revision)
    else:
        _require(kind == "probe" and _id(body["owner"]) == owner, "unknown lighting body or owner")
        obj = applier._get(owner)
        _require(obj is not None and not _protected_probe(obj), "missing or overridden probe")
        if "retire" in body:
            _require(body["retire"] is True and _id(body["revision"]) == revision,
                     "invalid probe retirement")
            role = ("irradiance", "reflection")[_enum(body["kind"], 2)]
            obj.pop("blendity_probe_" + role, None)
            status = "Retired " + role + " metadata"
        else:
            plan = probe_plan(body, engine)
            obj["blendity_probe_" + plan["kind"]] = json.dumps(plan)
            status = plan["status"]
    if kind in ("environment", "lights"):
        applier.lighting_epoch = getattr(applier, "lighting_epoch", 0) + 1
    revisions[key] = revision
    return status


def receive(applier, msg, att):
    """Called after 1115 binding checks. Rejected updates do not advance the revision."""
    try:
        _require(not att, "unexpected lighting attachment")
        applier.status125 = _receive(applier, msg)
        return True
    except (KeyError, TypeError, AttributeError, ValueError, ReferenceError, RuntimeError, OverflowError) as exc:
        applier.status125 = f"Lighting skipped: {exc}"
        return False


LL125_HANDLERS = {"lights": (1, receive)}

# Probe groups and reflection metadata use the lights handler and its existing binding.
LL125_FEATURES = {"probes": 1, "environment": 1, "lighting126": 1}


def offer_features(handlers):
    return LL125_FEATURES if handlers.get("lights") == LL125_HANDLERS["lights"] else {}
