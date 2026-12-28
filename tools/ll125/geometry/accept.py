"""Compare normalized receiver measurements with the round 1138 source."""
import argparse
from copy import deepcopy
import json
from pathlib import Path
import re
import sys

ENGINES = ("Unity", "Unreal", "Godot", "Blender")


def fixture():
    # Two indexed triangles with a mirrored second UV island across the diagonal.
    panel = {
        "positions": [[0, 0, 0], [1, 0, 0], [1, 1, 0], [0, 1, 0]],
        "indices": [0, 1, 2, 0, 2, 3],
        "slots": [0, 1],
        "uv0": [[0, 0], [1, 0], [1, 1], [1, 0], [0, 1], [1, 1]],
        "uv2": [[.125, .125], [.375, .125], [.375, .375],
                [.625, .625], [.875, .875], [.625, .875]],
        "normals": [[0, 0, 1] for _ in range(6)],
        "tangents": [[1, 0, 0, 1] if i < 3 else [-1, 0, 0, -1] for i in range(6)],
    }
    identity = [[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, 0]]
    before = {
        "panel": panel,
        "sharedMesh": True,
        "a": {"world": identity, "materials": ["paint", "trim"]},
        "b": {"world": [[1, 0, 0, 3], [0, 1, 0, 0], [0, 0, 1, 0]],
              "materials": ["paint", "local"], "localRoughness": .75},
        "paint": {"occlusion": .2, "roughness": .4, "metallic": .8,
                  "seamA": 0, "seamB": 1, "opacity": .6},
        "modifierBounds": [[0, 0, 0], [2, 1, 1]],
        "lod": {"level": 0, "indices": [0, 1, 2, 0, 2, 3]},
        "skin": {"weights": [[1, 0], [.75, .25], [0, 1]],
                 "tipTranslation": [0, 0, 0],
                 "posed": [[0, 0, 0], [1, 0, 0], [0, 1, 0]]},
        "calibration": {"uv2": [1, 2, 3, 4], "metallic": [0, .5, 1],
                        "roughness_squared": [.0625, .25, 1],
                        "alpha": [0, 0, 1, .25, 0, .75, .5, 0, .5, 1, 0, 0]},
    }
    after = deepcopy(before)
    after["a"] = {"world": [[0, -1, 0, 1], [2, 0, 0, 2], [0, 0, 1, 3]],
                  "materials": ["accent", "trim"]}
    after["modifierBounds"][1][0] = 3
    after["lod"] = {"level": 1, "indices": [0, 1, 2]}
    after["skin"]["tipTranslation"][2] = 1
    after["skin"]["posed"][1][2] = .25
    after["skin"]["posed"][2][2] = 1
    return {"baseline": before, "interrupted": deepcopy(before),
            "edited": after, "reopened": deepcopy(after)}


def compare(expected, actual, path, engine=None):
    if isinstance(expected, dict) and isinstance(actual, dict):
        for key in expected.keys() - actual.keys():
            yield f"{path}.{key} missing"
        for key in actual.keys() - expected.keys():
            yield f"{path}.{key} unexpected"
        for key in expected.keys() & actual.keys():
            yield from compare(expected[key], actual[key], f"{path}.{key}", engine)
    elif isinstance(expected, list) and isinstance(actual, list):
        if len(expected) != len(actual):
            yield f"{path} expected length {len(expected)}, got {len(actual)}"
        for i, (left, right) in enumerate(zip(expected, actual)):
            yield from compare(left, right, f"{path}[{i}]", engine)
    elif type(expected) in (int, float) and type(actual) in (int, float):
        # Godot 4.7.2 ArrayMesh readback of this axis-aligned fixture.
        tolerance = 1e-5
        if engine == "Godot" and expected == 0 and re.search(
                r"\.panel\.(normals|tangents)\[\d+\]\[[012]\]$", path):
            tolerance = 4.6e-5
        if not abs(actual - expected) <= tolerance:
            yield f"{path} expected {expected}, got {actual}"
    elif type(expected) is not type(actual) or expected != actual:
        yield f"{path} expected {expected!r}, got {actual!r}"


def failures(report):
    if not isinstance(report, dict) or set(report) != {"engine", "revision", "states"}:
        return ["expected engine, revision and states"]
    errors = []
    if report["engine"] not in ENGINES:
        errors.append("unknown engine")
    revision = report["revision"]
    if not isinstance(revision, str) or not re.fullmatch("[0-9a-f]{40}", revision):
        errors.append("expected full lowercase git revision")
    return errors + sorted(compare(fixture(), report["states"], "states", report["engine"]))


def unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"duplicate field {key}")
        result[key] = value
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--fixture", action="store_true")
    mode.add_argument("observed", type=Path, nargs="?")
    args = parser.parse_args()
    if args.fixture:
        print(json.dumps(fixture(), indent=2))
        return 0
    try:
        report = json.loads(args.observed.read_text(encoding="utf-8-sig"), object_pairs_hook=unique)
        errors = failures(report)
    except (ValueError, OSError, OverflowError, RecursionError) as exc:
        print(exc, file=sys.stderr)
        return 2
    if errors:
        print(*errors, sep="\n", file=sys.stderr)
        return 1
    print(report["engine"], report["revision"], "matches fixture. Verify capture provenance separately.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
