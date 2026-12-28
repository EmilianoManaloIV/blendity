"""Normalize native object reads without importing the reference fixture."""
import argparse
import json
import math
from pathlib import Path

import accept

# Source component -> signed native component, one based.
AXES = {"Unity": (1, 2, 3), "Unreal": (2, 3, 1),
        "Godot": (-1, 2, 3), "Blender": (-1, 3, -2)}
STAGES = ("baseline", "interrupted", "edited", "reopened")


def groups(values, width):
    if len(values) % width or any(type(x) not in (int, float) or not math.isfinite(x) for x in values):
        raise ValueError("invalid native attribute")
    return [values[i:i+width] for i in range(0, len(values), width)]


def normalize(raw, aliases=None):
    aliases = {} if aliases is None else aliases
    if not isinstance(aliases, dict) or any(not k or not isinstance(v, str) or not v for k, v in aliases.items()):
        raise ValueError("invalid material aliases")
    engine = raw["engine"]
    axes = AXES[engine]
    unit = .01 if engine == "Unreal" else 1
    flip_v = engine in ("Godot", "Unreal")

    def xyz(p, scale=1):
        return [p[abs(i)-1] * scale * (1 if i > 0 else -1) for i in axes]

    def positions(obj):
        return [xyz(p, unit) for p in groups(obj["p"], 3)]

    def corners(rows):
        if len(rows) % 3:
            raise ValueError("incomplete triangle")
        if engine in ("Blender", "Unreal"):
            rows[1::3], rows[2::3] = rows[2::3], rows[1::3]
        return rows

    def geometry(obj):
        panel = {"positions": [], "indices": [], "slots": obj["slots"]}
        for p in corners(positions(obj)):
            if p not in panel["positions"]:
                panel["positions"].append(p)
            panel["indices"].append(panel["positions"].index(p))
        if obj.get("n"):
            panel["normals"] = [xyz(n) for n in corners(groups(obj["n"], 3))]
        if obj.get("t"):
            sign = (-1 if engine in ("Blender", "Godot") else 1) * (-1 if flip_v else 1)
            panel["tangents"] = [xyz(t) + [sign*t[3]] for t in corners(groups(obj["t"], 4))]
        for key in ("uv0", "uv2"):
            if obj.get(key):
                panel[key] = [[u, 1-v if flip_v else v] for u, v in corners(groups(obj[key], 2))]
        return panel

    state = {}
    for key in ("a", "b"):
        obj = raw[key]
        matrix = groups(obj["world"], 4)
        if len(matrix) != 3:
            raise ValueError("expected affine matrix")
        world = []
        for i in axes:
            row = matrix[abs(i)-1]
            world.append(xyz(row, 1 if i > 0 else -1) + [row[3]*unit*(1 if i > 0 else -1)])
        state[key] = {"world": world, "materials": [aliases.get(m, m) for m in obj["materials"]]}
    if "localRoughness" in raw["b"]:
        state["b"]["localRoughness"] = raw["b"]["localRoughness"]
    state["sharedMesh"] = bool(raw["a"]["mesh"]) and raw["a"]["mesh"] == raw["b"]["mesh"]
    state["panel"] = geometry(raw["a"])
    if not state["panel"]["positions"]:
        raise ValueError("no native panel geometry")
    if not raw["b"].get("p") or geometry(raw["b"]) != state["panel"]:
        raise ValueError("sibling geometry diverged")
    if "paint" in raw["b"]:
        state["paint"] = raw["b"]["paint"]
    if raw.get("modifier", {}).get("p"):
        points = positions(raw["modifier"])
        state["modifierBounds"] = [[op(col) for col in zip(*points)] for op in (min, max)]
    if raw.get("lod", {}).get("p"):
        lod = raw["lod"]
        # Use panel vertex IDs even for a reduced triangle.
        state["lod"] = {"indices": [state["panel"]["positions"].index(p)
                                    for p in corners(positions(lod))]}
        if "level" in lod:
            state["lod"]["level"] = lod["level"]
    if raw.get("skin"):
        skin = raw["skin"]
        out = state["skin"] = {}
        if skin.get("p"):
            out["posed"] = corners(positions(skin)) if engine == "Unreal" else positions(skin)
        if skin.get("weights"):
            out["weights"] = groups(skin["weights"], 2)
        if skin.get("tip"):
            out["tipTranslation"] = xyz(skin["tip"], unit)
    return state


def supplement(state, extra):
    for key, value in extra.items():
        if key not in state:
            state[key] = value
        elif isinstance(value, dict) and isinstance(state[key], dict):
            supplement(state[key], value)
        else:
            raise ValueError("cannot replace native reading " + key)


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"), object_pairs_hook=accept.unique)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("revision")
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    report = {"revision": args.revision, "states": {}}
    mapping = args.directory / "materials.json"
    aliases = read(mapping) if mapping.exists() else {}
    names = set()
    for stage in STAGES:
        raw = read(args.directory / (stage + ".json"))
        if report.setdefault("engine", raw["engine"]) != raw["engine"]:
            parser.error("mixed engines")
        state = normalize(raw, aliases)
        for key in ("a", "b"):
            names.update(raw[key]["materials"])
        if len({aliases.get(m, m) for m in names}) != len(names):
            parser.error("material aliases collapse distinct bindings")
        extra = args.directory / (stage + ".extra.json")
        if extra.exists():
            additional = read(extra)
            if set(additional) - {"calibration", "paint", "skin", "lod"}:
                parser.error("unsupported supplemental field")
            for obj in ("skin", "lod"):
                if obj in additional and not raw.get(obj, {}).get("p"):
                    parser.error("missing native geometry for " + obj)
            supplement(state, additional)
        report["states"][stage] = state
    data = json.dumps(report, allow_nan=False, indent=2)
    with args.output.open("x", encoding="utf-8") as file:
        file.write(data)
    errors = accept.failures(report)
    for error in errors:
        print(error)
    return int(bool(errors))


if __name__ == "__main__":
    raise SystemExit(main())
