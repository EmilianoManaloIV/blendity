# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare observed native properties with controlled edits and captured wire values."""
import argparse
import json
import math
import sys
from pathlib import Path

from audit_driver import audit
from verify import APPS, SCENES, read, require


def controls(path):
    groups = {}
    changed = {}
    sky = None
    with path.open("rb") as stream:
        while line := stream.readline():
            msg = json.loads(line)
            stream.seek(msg.get("bin", 0), 1)
            if msg["t"] == "ll125_lights" and msg["owner"] == "0":
                sky = msg["body"]
            if msg["t"] == "vg1" and msg.get("op") == "set":
                key = msg["group"]
                if key not in groups:
                    groups[key] = msg["enabled"]
                changed[key] = msg["enabled"]
    return sky, groups, changed


def rgb(actual, target, tolerance):
    return (isinstance(actual, list) and len(actual) == 3 and
            all(abs(x-y) <= tolerance for x, y in zip(actual, target)))


def environment(app, row, source):
    if not source or source["mode"] != 0:
        return False
    fields = ["ground", "equator", "sky"]
    if app == "blender":
        colors = row.get("gradient", [])
        if len(colors) != 3:
            return False
        row = dict(row, **dict(zip(fields, colors)))
    if app == "unity" and row.get("ambient") != "Trilight":
        return False
    if app == "unreal":
        if row.get("skyCount") != 1:
            return False
        fields.remove("equator")  # SkyLight approximates the gradient with two tints.
    return (abs(row.get("strength", -1) - source["strength"]) < .001 and
            all(rgb(row.get(k), source[k], .006 if app == "unreal" else .001) for k in fields))


def values(app, row):
    if app == "blender":
        by_name = {o["name"]: o for o in row["objects"]}
        return row.get("fov"), by_name.get("LL1130Light", {}).get("energy")
    if app == "unreal":
        angle = math.radians(row.get("horizontalFov", -1))
        return math.degrees(2 * math.atan(math.tan(angle/2)*9/16)), row.get("lights", [])
    return row.get("fov"), row.get("intensity")


def group_matches(app, row, expected):
    observed = row.get("groups")
    if app == "unity":
        expected = sorted(f"{key}={int(enabled)}" for key, enabled in expected.items())
    elif app == "unreal":
        enabled = sum(expected.values())
        expected = [enabled, len(expected)-enabled]
    return observed == expected


def doubles(before, after):
    return bool(before and after and math.isclose(2*before, after, rel_tol=.002))


def check(root, scene, revision, *, strict=False):
    report = audit(root, scene, revision, strict=strict)
    folder = root / "run" / scene
    wire = root / "wire" / scene
    data = read(folder / "partial.json")
    group_count = int((folder / "edited1").read_text())
    for app in APPS:
        events = data["events"][app]
        sky, initial, changed = controls(wire / f"{app}-0.bin")
        if app == "blender":
            recovered, changed, _ = controls(wire / "blender-1.bin")
            require(sky == recovered, "world changed across reconnect")
        native = [values(app, row) for row in events]
        cameras, lights = zip(*native)
        vertices = [row.get("vertices", -1) for row in events]
        if app == "unreal":
            # Unlabelled visible native lights. Require one change with all others retained.
            initial_lights = sorted(lights[0])
            final_lights = sorted(lights[1])
            light = any(sorted(initial_lights[:i] + initial_lights[i+1:]) ==
                        sorted(final_lights[:j] + final_lights[j+1:]) and doubles(x, y)
                        for i, x in enumerate(initial_lights) for j, y in enumerate(final_lights))
            light = light and all(sorted(v) == final_lights for v in lights[2:])
        else:
            light = doubles(*lights[:2]) and all(v == lights[1] for v in lights[2:])
        groups = (len(initial) == group_count and initial.keys() == changed.keys() and
                  sum(initial[k] != changed[k] for k in initial) == 1 and
                  all(group_matches(app, row, changed if i else initial) for i, row in enumerate(events)))
        receipts = report[app]["receipts"]
        required = 2 if app == "blender" else 1
        report[app].update(
            environment_receipts=receipts.get("environment/applied") == required and
            not any(key.startswith("environment/") and key != "environment/applied" for key in receipts),
            authored_environment=sky,
            native_environment=[{k: row[k] for k in
                                 ("sky", "skyCount", "ambient", "gradient", "ground", "equator", "strength")
                                 if k in row} for row in events],
            native_groups=[row.get("groups") for row in events],
            gradient=all(environment(app, row, sky) for row in events),
            camera=all(f and abs(f-(65 if i else 55)) < .05 for i, f in enumerate(cameras)),
            light=light, mesh=vertices[0] > 0 and len(set(vertices)) == 1,
            groups=groups if group_count else "no source groups",
            vertices=vertices, fov=cameras, power=lights)
    return report


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("revision")
    parser.add_argument("--scene", choices=SCENES)
    args = parser.parse_args()
    scenes = [args.scene] if args.scene else SCENES
    results = {s: check(args.root, s, args.revision) for s in scenes}
    failures, gaps = [], []
    for scene, records in results.items():
        for app, row in records.items():
            for field in ("environment_receipts", "gradient", "camera", "light", "mesh", "groups"):
                if row[field] == "no source groups":
                    gaps.append([scene, app, field])
                elif row[field] is not True:
                    failures.append([scene, app, field])
            for key in row["receipts"]:
                if not key.endswith("/applied"):
                    failures.append([scene, app, key])
    print(json.dumps(dict(revision=args.revision, scope="native observations, no render comparison",
                          failures=failures, unexercised=gaps, scenes=results), indent=2))
    sys.exit(1 if failures else 2 if gaps else 0)
