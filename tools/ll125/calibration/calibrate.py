"""Evaluate isolated calibration targets or check independently acquired samples."""
import argparse
import json
import math
from pathlib import Path

DATA = Path(__file__).resolve().parents[3] / "tests/fixtures/ll125/calibration"
DEFECTS = ("flip_uv", "double_sun", "wrong_space", "off_axis")


def unique_object(pairs):
    obj = dict(pairs)
    if len(obj) != len(pairs):
        raise ValueError("duplicate probe key")
    return obj


def read(path):
    return json.loads(path.read_text(encoding="utf-8"), object_pairs_hook=unique_object)


def scene(defect=None):
    data = read(DATA / "scene.json")
    if defect == "flip_uv":
        for corner in data["uv2"]["corners"]:
            corner[1] = 1 - corner[1]
    elif defect == "double_sun":
        data["sun"]["normal_irradiance"] *= 2
    elif defect == "wrong_space":
        data["surface"]["encoding"] = "linear"
    elif defect == "off_axis":
        data["camera"]["origin"][0] += 0.1
    elif defect is not None:
        raise ValueError("unknown defect")
    return data


def project(camera):
    width, height = camera["resolution"]
    focal = height / (2 * math.tan(math.radians(camera["vertical_fov_degrees"]) / 2))
    pixels = []
    for point in camera["landmarks"]:
        x, y, z = (a - b for a, b in zip(point, camera["origin"]))
        if z <= 0:
            raise ValueError("landmark behind camera")
        pixels.extend([width / 2 + focal * x / z, height / 2 - focal * y / z])
    return pixels


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def decode(value):
    if value <= 0.04045:
        return value / 12.92
    return ((value + 0.055) / 1.055) ** 2.4


def sample(data):
    sun, point, uv = data["sun"], data["point"], data["uv2"]
    surface, mirror, alpha = data["surface"], data["reflection"], data["alpha"]
    cosine = max(0, dot(sun["normal"], sun["toward_light"]))
    ray, normal = mirror["incident"], mirror["normal"]
    factor = 2 * dot(ray, normal) / dot(normal, normal)
    reflected = [a - factor * b for a, b in zip(ray, normal)]
    side = "positive" if reflected[0] > 0 else "negative"
    # Interpolate at the four quadrant centres of this affine UV chart.
    bl, br, tr, tl = uv["corners"]
    texels = []
    for corner in (bl, br, tl, tr):
        u, v = (0.25 + 0.5 * value for value in corner)
        texels.append(uv["page"][int(2 * v)][int(2 * u)])
    return {
        "camera": project(data["camera"]),
        "sun": [sun["diffuse"] * sun["normal_irradiance"] * cosine / math.pi],
        "point": [point["candela"] / d**2 for d in point["distances_m"]],
        "uv2": texels,
        "swatches": [decode(c) if surface["encoding"] == "srgb" else c
                     for rgb in surface["swatches"] for c in rgb],
        "metallic": surface["metallic"],
        "roughness_squared": [r**2 for r in surface["roughness"]],
        "reflection": reflected,
        "mirror_rgb": mirror[f"environment_{side}_x"],
        "alpha": [a * fg + (1 - a) * bg for a in alpha["coverage"]
                  for fg, bg in zip(alpha["foreground"], alpha["background"])],
    }


def failures(observed):
    expected = read(DATA / "expected.json")
    if not isinstance(observed, dict):
        raise ValueError("expected probe object")
    failed = set(observed) ^ set(expected)
    for key in observed.keys() & expected.keys():
        values, target = observed[key], expected[key]
        if not isinstance(values, list) or len(values) != len(target):
            failed.add(key)
        elif any(type(v) not in (int, float) or not math.isfinite(v)
                 or abs(v - t) > 1e-6 for v, t in zip(values, target)):
            failed.add(key)
    return sorted(failed)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--defect", choices=DEFECTS)
    mode.add_argument("--observed", type=Path)
    args = parser.parse_args()
    try:
        values = read(args.observed) if args.observed else sample(scene(args.defect))
        failed = failures(values)
        print(json.dumps({"failed": failed, "observed": values}, allow_nan=False))
        return int(bool(failed))
    except (ValueError, OSError, OverflowError, RecursionError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    raise SystemExit(main())
