# SPDX-License-Identifier: GPL-2.0-or-later
"""Explicit Blender 5.2 background comparison settings. No network handlers."""

from math import isfinite, isclose

ENGINES = {"BlenderEevee": "BLENDER_EEVEE", "BlenderCycles": "CYCLES"}
VIEWS = {"standard": "Standard", "agx": "AgX"}
IDS = ("hardware", "scene", "revision", "camera", "pose")
FIELDS = set(IDS) | set("""
profile frame time_us seed width height crop eye projection near_m far_m lens
sensor_mm pixel_aspect shift_x shift_y exposure_ev view samples
""".split())


def _number(value, name, low, high, kind=(int, float)):
    if type(value) not in kind or not low <= value <= high or not isfinite(value):
        raise ValueError(f"Invalid {name}, expected {low} through {high}")


def _color(rgb):
    if type(rgb) is not list or len(rgb) != 3:
        raise ValueError("Expected linear RGB triplet")
    for value in rgb:
        _number(value, "linear channel", 0, 65504)


def validate(q):
    if type(q) is not dict or not FIELDS <= q.keys():
        raise ValueError("Incomplete capture request")
    if q.keys() - FIELDS - {"world", "mist"}:
        raise ValueError("Unsupported effect or field, remove it on both copies and recapture")
    for key in IDS:
        s = q[key]
        if type(s) is not str or not 1 <= len(s) <= 128 or not all(33 <= ord(c) <= 126 for c in s):
            raise ValueError(f"Invalid {key} identifier")
    if q["profile"] not in tuple(ENGINES) or q["view"] not in tuple(VIEWS):
        raise ValueError("Use BlenderEevee or BlenderCycles with standard or agx")
    if q["eye"] not in ("Mono", "Left", "Right"):
        raise ValueError("Select one evaluated eye camera")
    _number(q["frame"], "frame", -1048574, 1048574, (int,))
    _number(q["time_us"], "clock", -(2**63), 2**63 - 1, (int,))
    _number(q["seed"], "seed", 0, 0 if q["profile"] == "BlenderEevee" else 2147483647, (int,))
    _number(q["samples"], "samples", 1, 4096, (int,))
    for key in ("width", "height"):
        _number(q[key], key, 4, 16384, (int,))
    if q["width"] * q["height"] > 8388608:
        raise ValueError("Frame exceeds comparison budget")
    crop = q["crop"]
    if type(crop) is not list or len(crop) != 4 or any(type(v) is not int for v in crop):
        raise ValueError("Expected integer crop [left, top, width, height]")
    x, y, w, h = crop
    if min(x, y) < 0 or min(w, h) < 1 or x + w > q["width"] or y + h > q["height"]:
        raise ValueError("Crop outside frame")
    _number(q["near_m"], "near clip", 1e-5, 1e7)
    _number(q["far_m"], "far clip", q["near_m"], 1e8)
    if q["far_m"] == q["near_m"]:
        raise ValueError("Empty clip range")
    if q["projection"] == "Perspective":
        _number(q["sensor_mm"], "horizontal sensor", 1, 100)
        _number(q["lens"], "lens", 1, 5000)
    elif q["projection"] == "Orthographic":
        _number(q["sensor_mm"], "orthographic sensor", 0, 0)
        _number(q["lens"], "horizontal span", 1e-4, 1e6)
    else:
        raise ValueError("Unsupported projection, select a perspective or orthographic camera")
    _number(q["pixel_aspect"], "pixel aspect", 0.01, 100)
    for key in ("shift_x", "shift_y"):
        _number(q[key], key, -10, 10)
    _number(q["exposure_ev"], "exposure", -32, 32)
    if "world" in q:
        _color(q["world"])
    if "mist" in q:
        m = q["mist"]
        if type(m) is not dict or m.keys() != {"start", "depth", "color"}:
            raise ValueError("Mist requires start, depth and color")
        _number(m["start"], "mist start", 0, 1e6)
        _number(m["depth"], "mist depth", 0.001, 1e6)
        _color(m["color"])


def setting(owner, key, value):
    setattr(owner, key, value)
    actual = getattr(owner, key)
    if actual != value and not (isinstance(actual, float) and isclose(actual, value, rel_tol=1e-6)):
        raise ValueError(f"Blender could not apply {key}={value}, got {actual}")
    return actual


def configure(scene, camera, q):
    """Configure disposable data only. One Blender unit is one metre."""
    r = scene.render
    setting(r, "engine", ENGINES[q["profile"]])
    r.use_border = r.use_multiview = r.use_sequencer = r.use_stamp = False
    r.use_motion_blur = r.film_transparent = r.use_compositing = False
    r.resolution_percentage = 100
    r.dither_intensity = 0
    setting(r, "resolution_x", q["width"])
    setting(r, "resolution_y", q["height"])
    aspect = q["pixel_aspect"]
    setting(r, "pixel_aspect_x", max(1, aspect))
    setting(r, "pixel_aspect_y", max(1, 1 / aspect))
    if r.engine == "CYCLES":
        c = scene.cycles
        c.use_animated_seed = c.use_denoising = c.use_adaptive_sampling = False
        setting(c, "seed", q["seed"])
        setting(c, "samples", q["samples"])
        # Film exposure scales the linear buffer independently of the display EV.
        setting(c, "film_exposure", 1.0)
        setting(c, "use_sample_subset", False)
        setting(c, "use_layer_samples", "IGNORE")
        c.time_limit = 0
    else:
        setting(scene.eevee, "taa_render_samples", q["samples"])
    camera.dof.use_dof = False
    camera.sensor_fit = "HORIZONTAL"
    if q["projection"] == "Perspective":
        camera.type = "PERSP"
        setting(camera, "sensor_width", q["sensor_mm"])
        setting(camera, "lens", q["lens"])
    else:
        camera.type = "ORTHO"
        setting(camera, "ortho_scale", q["lens"])
    setting(camera, "clip_start", q["near_m"])
    setting(camera, "clip_end", q["far_m"])
    if camera.clip_end <= camera.clip_start:
        raise ValueError("Clip range collapsed at Blender precision")
    for key in ("shift_x", "shift_y"):
        setting(camera, key, q[key])
    scene.display_settings.display_device = "sRGB"
    v = scene.view_settings
    setting(v, "view_transform", VIEWS[q["view"]])
    v.look = "None"
    v.use_curve_mapping = v.use_white_balance = False
    v.gamma = 1
    setting(v, "exposure", q["exposure_ev"])
