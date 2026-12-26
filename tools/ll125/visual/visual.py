"""Offline paired capture diagnostics. No automatic approval."""
import hashlib
import json
import math
import struct
import sys
from math import atan2, cos, degrees, exp, hypot, radians, sin, sqrt
from pathlib import Path
from statistics import median

SCENES = "northlight freight festival mansion mixed outdoor night underwater character vr".split()
PROFILES = ("UnityBuiltin UnityUrp UnityHdrp UnrealLumen UnrealStatic UnrealPath "
            "GodotForwardPlus GodotMobile GodotCompatibility BlenderEevee BlenderCycles").split()
GROUPS = "lit shadow sky neutral color".split()


def lab(rgb):
    """sRGB bytes to D65 Lab."""
    def decode(v):
        v /= 255
        return v / 12.92 if v <= .04045 else ((v + .055) / 1.055) ** 2.4

    def f(t):
        return t ** (1 / 3) if t > (6 / 29) ** 3 else t * 841 / 108 + 4 / 29

    r, g, b = map(decode, rgb)
    x = f((.4124564*r + .3575761*g + .1804375*b) / .95047)
    y = f(.2126729*r + .7151522*g + .072175*b)
    z = f((.0193339*r + .119192*g + .9503041*b) / 1.08883)
    return 116*y - 16, 500*(x-y), 200*(y-z)


def delta_e(first, second):
    """CIEDE2000 with unit parametric factors, angles in degrees."""
    l1, a1, b1 = first
    l2, a2, b2 = second

    def weight(c):
        return sqrt(c**7 / (c**7 + 25**7))

    factor = 1 + .5 * (1 - weight((hypot(a1, b1) + hypot(a2, b2)) / 2))
    a1 *= factor
    a2 *= factor
    c1, c2 = hypot(a1, b1), hypot(a2, b2)
    h1, h2 = degrees(atan2(b1, a1)) % 360, degrees(atan2(b2, a2)) % 360
    dh = h2 - h1
    h = (h1 + h2) / 2
    if c1*c2 == 0:
        dh, h = 0, h1 + h2
    elif abs(dh) > 180:
        dh += -360 if dh > 0 else 360
        h += 180 if h < 180 else -180
    c = (c1 + c2) / 2
    t = (1 - .17*cos(radians(h-30)) + .24*cos(radians(2*h))
         + .32*cos(radians(3*h+6)) - .20*cos(radians(4*h-63)))
    offset = ((l1+l2)/2 - 50)**2
    dl = (l2-l1) / (1 + .015*offset/sqrt(20+offset))
    dc = (c2-c1) / (1 + .045*c)
    hue = 2*sqrt(c1*c2)*sin(radians(dh/2)) / (1 + .015*c*t)
    rotation = -2*weight(c)*sin(radians(60*exp(-((h-275)/25)**2)))
    return sqrt(dl*dl + dc*dc + hue*hue + rotation*dc*hue)


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def label(s):
    return isinstance(s, str) and bool(s.strip())


def identifier(v):
    return label(v) and len(v) <= 128 and all(33 <= ord(c) <= 126 for c in v)


def number(v):
    return type(v) in (int, float) and math.isfinite(v) and abs(v) < 1e30


def pixels(path, digest, linear, coords):
    stride = 12 if linear else 3
    require(path.stat().st_size == 1920*1080*stride, f"{path.name} size")
    data = path.read_bytes()
    require(hashlib.sha256(data).hexdigest() == digest, f"{path.name} digest")
    result = []
    for x, y in coords:
        rgb = struct.unpack_from("<fff" if linear else "BBB", data, (1920*y+x)*stride)
        require(all(number(v) for v in rgb), "invalid probe")
        result.append(.2126*rgb[0]+.7152*rgb[1]+.0722*rgb[2] if linear else lab(rgb))
    return result


def validate_sampler_evidence(value):
    """Validate only the observed Mansion pilot policy. No Look match is implied."""
    expected = dict(version=2, policy="center1-ev0-v1",
                    reference=dict(algorithm="path-center", samples=1, seed_state="applied", seed=1),
                    destination=dict(algorithm="urp-center", samples=1, seed_state="inapplicable", seed=None))
    # Plain dict equality would allow true and 1.0 in integer fields.
    require(json.dumps(value, sort_keys=True, allow_nan=False) ==
            json.dumps(expected, sort_keys=True), "unsupported sampler evidence")


def sampler_evidence(transaction):
    """Project a validated 1365 transaction without defaulting missing seeds to null."""
    result = dict(version=2, policy="center1-ev0-v1")
    for role, side, state in (("sender", "reference", "applied"),
                              ("receiver", "destination", "inapplicable")):
        receipt = transaction.get(role) if isinstance(transaction, dict) else None
        require(isinstance(receipt, dict) and receipt.get("scene") == "mansion"
                and receipt.get("eye") == "Mono" and receipt.get("policy") == result["policy"]
                and {"algorithm", "samples", "seed"} <= receipt.keys(), "missing sampler control " + role)
        result[side] = dict(algorithm=receipt["algorithm"], samples=receipt["samples"],
                            seed_state=state, seed=receipt["seed"])
    validate_sampler_evidence(result)
    return result


def validate(m, scene, profile, eye, output):
    require("sampler" not in m and "seed_state" not in m, "diagnostic sampler on v1 output")
    linear = output == "Linear"
    expected = dict(version=1, scene=scene, profile=profile, eye=eye, output=output,
                    width=1920, height=1080, crop=[0, 0, 1920, 1080],
                    color_space="Rec709" if linear else "sRGB")
    for key, val in expected.items():
        require(m[key] == val and type(m[key]) is type(val), key)
    require(all(type(v) is int for v in m["crop"]), "crop")
    for key in "build hardware camera revision pose view quality jitter denoise".split():
        require(identifier(m[key]), key)
    for key in "frame time_us seed".split():
        require(type(m[key]) is int and m[key] >= 0, key)
    for key in "near_m far_m lens sensor_mm pixel_aspect shift_x shift_y exposure_ev".split():
        require(number(m[key]), key)
    require(0 < m["near_m"] < m["far_m"] and m["lens"] > 0 and m["pixel_aspect"] > 0,
            "invalid camera")
    require((m["projection"] == "Perspective" and m["sensor_mm"] > 0)
            or (m["projection"] == "Orthographic" and m["sensor_mm"] == 0), "projection")
    require(isinstance(m["filters"], list) and len(m["filters"]) <= 32
            and all(map(identifier, m["filters"])), "filters")
    require(not linear or m["view"] == "identity", "linear view")


def compare(folder, scene, profile, eye):
    raw = (folder / "pair.json").read_bytes()
    def unique(fields):
        record = dict(fields)
        require(len(record) == len(fields), "duplicate capture field")
        return record

    pair = json.loads(raw, object_pairs_hook=unique)
    require(all("sampler" not in entry and "seed_state" not in entry
                for entry in (pair, pair["reference"], pair["destination"])),
            "diagnostic sampler cannot lock a v1 pair")
    require(pair["route"] in ("native", "imported", "preview"), "unsupported route")
    require(type(pair["calibrated"]) is bool and pair["locked"] is True, "capture controls")
    require(isinstance(pair["exceptions"], list) and all(map(label, pair["exceptions"])), "exceptions")

    coords, ranges = probe_points(pair["probes"])
    display_only = all("Linear" not in pair[side] for side in ("reference", "destination"))
    outputs = ("Display",) if display_only else ("Linear", "Display")
    shared = None
    frames = {}
    inventory = {}
    for side in ("reference", "destination"):
        entry = pair[side]
        materials = entry["materials"]
        require(isinstance(materials, list) and all(map(label, materials)), "materials")
        inventory[side] = set(materials)
        marks = entry["landmarks"]
        require(isinstance(marks, dict) and marks and all(map(point, marks.values())), "landmarks")
        for output in outputs:
            m = entry[output]
            validate(m, scene, "Blendity" if side == "reference" else profile, eye, output)
            common = {k: v for k, v in m.items() if k not in
                      ("profile", "build", "hardware", "image", "output", "color_space", "view")}
            if shared is None:
                shared = common
            require(common == shared, "capture mismatch")
            for key in ("build", "hardware"):
                require(m[key] == entry[outputs[0]][key], key)
            require(m["view"] == pair["reference"][output]["view"], "view mismatch")
            frames[side, output] = pixels(folder / f"{side}.{output}.rgb", m["image"],
                                          output == "Linear", coords)

    metrics, failures, missing = measure(pair, inventory, frames, ranges, display_only)
    status = "blocked" if display_only else "review"
    run = {k: shared[k] for k in ("revision", "frame", "time_us", "seed", "exposure_ev",
                                  "quality", "filters", "jitter", "denoise")}
    for side in ("reference", "destination"):
        run[side] = {k: pair[side]["Display"][k] for k in ("hardware", "build", "view")}
    return dict(run=run, pose=shared["pose"], status="failed" if failures else status,
                reason="missing scene-linear pair" if display_only else "", metrics=metrics, missing=missing,
                failures=failures, route=pair["route"], exceptions=pair["exceptions"],
                calibrated=pair["calibrated"], revision=shared["revision"],
                manifest=hashlib.sha256(raw).hexdigest())


def point(p):
    return (isinstance(p, list) and len(p) == 2 and all(map(number, p))
            and 0 <= p[0] < 1920 and 0 <= p[1] < 1080)


def probe_points(probes):
    coords, ranges = [], {}
    for group in GROUPS:
        points = probes[group]
        require(isinstance(points, list) and points and all(point(p) and
                all(type(v) is int for v in p) for p in points), group)
        ranges[group] = slice(len(coords), len(coords)+len(points))
        coords.extend(points)
    require(len(set(map(tuple, coords))) == len(coords), "duplicate probe")
    return coords, ranges


def measure(pair, inventory, frames, ranges, display_only):
    require(inventory["reference"], "missing reference inventory")
    marks = pair["reference"]["landmarks"]
    observed = pair["destination"]["landmarks"]
    require(marks.keys() == observed.keys(), "landmark IDs")
    errors = [delta_e(x, y) for x, y in zip(frames["reference", "Display"],
                                            frames["destination", "Display"])]
    metrics = dict(landmark_px=max(math.dist(marks[k], observed[k]) for k in marks),
                   sky=median(errors[ranges["sky"]]),
                   neutral=median(errors[ranges["neutral"]]),
                   color=median(errors[ranges["color"]]))
    if not display_only:
        a, b = frames["reference", "Linear"], frames["destination", "Linear"]
        lit, shadow = ranges["lit"], ranges["shadow"]
        require(min(a[lit]) > 1e-6, "black reference")
        metrics["exposure"] = median(abs(y/x-1) for x, y in zip(a[lit], b[lit]))
        metrics["shadow"] = abs(median(a[shadow])/median(a[lit]) -
                                median(b[shadow])/max(1e-6, median(b[lit])))
    limits = dict(landmark_px=1, exposure=.05, shadow=.05, sky=3, neutral=3, color=3)
    failures = [k for k in metrics if pair["calibrated"] and metrics[k] > limits[k]]
    missing = sorted(inventory["reference"] - inventory["destination"])
    if missing:
        failures.append("missing_material")
    return metrics, failures, missing


def eye_status(eyes):
    if "Left" in eyes and "Right" in eyes and all("run" in e for e in eyes.values()):
        left, right = eyes["Left"], eyes["Right"]
        if (left["run"] != right["run"] or left["pose"] == right["pose"]
                or left["route"] != right["route"]
                or left["calibrated"] != right["calibrated"]):
            for item in eyes.values():
                if item["status"] == "review":
                    item["status"] = "blocked"
                item["reason"] = (item["reason"] + " stereo run or pose mismatch").strip()
    return min((e["status"] for e in eyes.values()), key=["failed", "blocked", "review"].index)


def matrix(root):
    for scene in SCENES:
        for profile in PROFILES:
            eyes = {}
            for eye in (("Left", "Right") if scene == "vr" else ("Mono",)):
                try:
                    eyes[eye] = compare(root / scene / profile / eye, scene, profile, eye)
                except (OSError, ValueError, TypeError, KeyError, OverflowError,
                        AttributeError, RecursionError, struct.error) as error:
                    eyes[eye] = dict(status="blocked", reason=str(error))
            status = eye_status(eyes)
            yield dict(scene=scene, profile=profile, status=status, eyes=eyes)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: visual.py CAPTURES")
    rows = list(matrix(Path(sys.argv[1])))
    print(json.dumps(rows, indent=2, allow_nan=False))
    sys.exit(int(any(row["status"] != "review" for row in rows)))
