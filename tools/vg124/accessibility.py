# SPDX-License-Identifier: GPL-2.0-or-later
"""Prepare Volume Groups keyboard runs and check their manual observations."""
import argparse
import hashlib
import json
from pathlib import Path
import re


def require(condition, message):
    if not condition:
        raise ValueError(message)


def unique(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, f"duplicate field {key}")
        result[key] = value
    return result


def fixtures(root):
    manifest = json.loads((root / "manifest.json").read_bytes(), object_pairs_hook=unique)
    require(manifest["version"] == 1, "expected fixture version 1")
    data, hashes = {}, {}
    for name in ("mansion", "stress"):
        filename = name + ".json"
        raw = (root / filename).read_bytes().replace(b"\r\n", b"\n")
        hashes[name] = hashlib.sha256(raw).hexdigest()
        require(hashes[name] == manifest["files"][filename], filename + " changed")
        scene = json.loads(raw, object_pairs_hook=unique)
        parts = [box["part"] for box in scene["boxes"]]
        count = 4 if name == "mansion" else 1024
        require(scene["name"] == name and parts == list(map(str, range(1, count + 1))),
                filename + " unexpected parts")
        data[name] = scene
    return data["mansion"], data["stress"], hashes


def mesh_scene(mansion, removed):
    """Legacy text meshes, no history or registry. XYZ bits select high corners."""
    owners = {}
    require(len(mansion["solidOwners"]) == len(mansion["solids"]), "owner count")
    for i, owner in enumerate(mansion["solidOwners"]):
        if i not in removed:
            owners.setdefault(owner, []).append(mansion["solids"][i])
    meshes, objects = ["blendity_scene 1"], []
    for index, (owner, solids) in enumerate(owners.items()):
        meshes.append(f'mesh {index} "Shell {owner}" 0 {8*len(solids)} {12*len(solids)}')
        for bounds in solids:
            for corner in range(8):
                vertex = [bounds[a + 3 * ((corner >> a) & 1)] for a in range(3)]
                meshes.append("v " + " ".join(map(str, vertex)))
        for base in range(0, len(solids)*8, 8):
            for a, b, c, d in ((0,4,6,2), (1,3,7,5), (0,1,5,4),
                               (2,6,7,3), (0,2,3,1), (4,5,7,6)):
                meshes.extend([f"f 3 {base+a} {base+b} {base+c}",
                               f"f 3 {base+a} {base+c} {base+d}"])
        meshes.append("end")
        objects.extend([f'object {owner} 0 "Shell {owner}" 1',
                        "transform 0 0 0 0 0 0 1 1 1 1 0 0 0",
                        "component MeshFilter 1", f"  Mesh {index}", "end",
                        "component MeshRenderer 1", "end", "end"])
    return "\n".join(meshes + objects) + "\n"


def stress_scene(stress):
    """Identity owners and one analytic box per owner, per vg124/save.cpp."""
    boxes = stress["boxes"]
    group, = stress["groups"]
    parts = [box["part"] for box in boxes]
    require(group["parts"] == parts, "unexpected stress selection")
    require(len({box["owner"] for box in boxes}) == len(parts), "duplicate stress owner")
    tokens = ["vg1", 1, len(parts)]
    objects = []
    for box in boxes:
        owner, part = box["owner"], box["part"]
        bounds = box["bounds"]
        center = [(a+b)/2 for a, b in zip(bounds[:3], bounds[3:])]
        half = [(b-a)/2 for a, b in zip(bounds[:3], bounds[3:])]
        tokens.extend([part, owner, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0,
                       *center, 1, *half, 0, part.encode().hex(), 1, 0, ""])
        objects.extend([f'object {owner} 0 "Room {part}" 1',
                        "transform 0 0 0 0 0 0 1 1 1 1 0 0 0", "end"])
    tokens.extend([1, group["id"], b"Stress".hex(), len(parts), *parts, 0,
                   1, 0, .2, .9, .4, 1, 0, 1, 1, 0, 4294967295, 1, 1, 1,
                   0, 0, 0, "end"])
    registry = "|".join(map(str, tokens))
    return "\n".join(["blendity_scene 1", 'scene "Stress"', "volume_groups " + registry,
                      *objects, ""])


THEMES = ("Dark", "Light", "Emiliano Dark", "Emiliano Light", "High Contrast")


def workflow(mansion, stress):
    edited = next(v for v in mansion["variants"] if v["name"] == "edited")
    target = mansion["groups"][0]["parts"]
    large = stress["groups"][0]["parts"]
    return {
        "discover": "Find Volume Groups from the guide and open from the keyboard.",
        "legacy": "Open intact.scene. Confirm empty groups and disabled Apply without selection.",
        "preview": "Select both shells. Preview without editing either mesh. Check seed prompts by text.",
        "cancel": "Escape. Check original selection, focus and unchanged scene.",
        "group": f"Open mansion.scene. Pick {target} and use Manage / New. Leave B out.",
        "undo": "Undo once. Only Gallery and Alarm should remain. Check unchanged geometry.",
        "redo": "Redo and confirm exact membership.",
        "damage": "Remove C from the group explicitly. Verify B and the source remain untouched.",
        "invalid": "Try adding missing member 99999. Check a text error and unchanged membership.",
        "repair": "Restore C through member editing. Save a copy, reopen and verify membership.",
        **{f"seed_{part}": f"In leaking.scene preview Shell 10 at {mansion['seeds'][int(part)-1]}. "
                            "Read the failure and verify the row cannot be checked."
           for part in edited["review"]},
        "leaks": f"Record all failed parts across the seed checks {edited['review']} by text.",
        "safe": "Check failed rows excluded, Enter cannot commit them and Escape leaves no edits.",
        "navigate": f"On stress, visit {large[0]}, {large[len(large)//2]}, {large[-1]}, {large[0]} with visible focus.",
    }, {
        "group": target, "redo": target, "damage": [p for p in target if p != "3"],
        "repair": target, "leaks": edited["review"],
        "navigate": [large[0], large[len(large)//2], large[-1], large[0]],
    }


def template(mansion, stress, hashes):
    steps, _ = workflow(mansion, stress)
    runs = {}
    for layout in ("640px@100%", "280px@200%"):
        runs[layout] = {
            "keyboard_only": None, "grayscale": None, "no_clipping": None,
            "steps": {key: {"task": task, "keys": "", "focus": "", "visible_text": "",
                            "passed": None, "parts": []} for key, task in steps.items()}
        }
    return {"revision": "", "fixtures": hashes, "operator": "", "runs": runs,
            "contrast": {theme: {role: ["", ""] for role in ("normal", "dim", "failure")}
                         for theme in THEMES}}


def luminance(rgb):
    require(isinstance(rgb, str) and re.fullmatch("#[a-fA-F0-9]{6}", rgb), "expected #RRGGBB")
    channels = [int(rgb[i:i+2], 16) / 255 for i in (1, 3, 5)]
    linear = [v / 12.92 if v <= .04045 else ((v + .055) / 1.055)**2.4 for v in channels]
    return sum(a*b for a, b in zip(linear, (.2126, .7152, .0722)))


def validate(report, revision, mansion, stress, hashes):
    require(re.fullmatch("[0-9a-f]{40}", revision) and report["revision"] == revision,
            "candidate mismatch")
    require(report["fixtures"] == hashes, "fixture mismatch")
    require(isinstance(report["operator"], str) and report["operator"].strip(), "missing operator")
    expected = template(mansion, stress, hashes)
    _, parts = workflow(mansion, stress)
    for layout, plan in expected["runs"].items():
        run = report["runs"][layout]
        for flag in ("keyboard_only", "grayscale", "no_clipping"):
            require(run[flag] is True, layout + " " + flag)
        for key, step in plan["steps"].items():
            row = run["steps"][key]
            label = layout + " " + key
            require(row["task"] == step["task"] and row["passed"] is True, label)
            for field in ("keys", "focus", "visible_text"):
                require(isinstance(row[field], str) and row[field].strip(), label + " " + field)
            if key not in parts:
                require(row["parts"] == [], label + " unexpected parts")
            else:
                actual = row["parts"]
                require(isinstance(actual, list) and
                        (actual == parts[key] if key == "navigate" else sorted(actual) == sorted(parts[key])),
                        label + " unexpected parts")
    for theme, roles in expected["contrast"].items():
        for role in roles:
            fg, bg = report["contrast"][theme][role]
            lo, hi = sorted((luminance(fg), luminance(bg)))
            require((hi + .05) / (lo + .05) >= 4.5, theme + " " + role + " below 4.5")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fixtures", type=Path, default=Path("tests/fixtures/vg124"))
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--plan", action="store_true")
    mode.add_argument("--prepare", type=Path, help="new scratch directory")
    mode.add_argument("--evidence", type=Path)
    parser.add_argument("--revision")
    args = parser.parse_args()
    try:
        mansion, stress, hashes = fixtures(args.fixtures)
        if args.evidence:
            report = json.loads(args.evidence.read_bytes(), object_pairs_hook=unique)
            validate(report, args.revision or "", mansion, stress, hashes)
            print("Manual report checks passed for", args.revision)
        else:
            plan = json.dumps(template(mansion, stress, hashes), indent=2)
            if args.prepare:
                edited = next(v for v in mansion["variants"] if v["name"] == "edited")
                args.prepare.mkdir()
                for name, removed in (("intact", []), ("leaking", edited["remove"])):
                    (args.prepare / (name + ".scene")).write_text(mesh_scene(mansion, removed), encoding="utf8")
                (args.prepare / "stress.scene").write_text(stress_scene(stress), encoding="utf8")
                (args.prepare / "report.json").write_text(plan, encoding="utf8")
            else:
                print(plan)
    except (OSError, ValueError, KeyError, TypeError, IndexError, StopIteration) as exc:
        parser.error(f"invalid audit input: {exc}")


if __name__ == "__main__":
    main()
