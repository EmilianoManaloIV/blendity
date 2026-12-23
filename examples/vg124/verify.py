# SPDX-License-Identifier: GPL-2.0-or-later
"""Reproduce the text scenes and check point crossings against reference paths."""
import argparse
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent


def encoded(text):
    return text.encode().hex()


def registry(boxes, groups):
    # Native scene record order from src/scene/vg124/save.cpp, identity owners.
    tokens = ["vg1", 1, len(boxes)]
    for index, box in enumerate(boxes, 1):
        b = box["bounds"]
        pairs = list(zip(b[:3], b[3:]))
        center = [(x+y)/2 for x, y in pairs]
        half = [(y-x)/2 for x, y in pairs]
        if box["part"] != str(index) or min(half) <= 0:
            raise ValueError(box)
        tokens.extend([index, box["owner"], 0, 0, 1, 0, 0, 0, 0, 1, 0, 0,
                       0, 0, 1, 0, *center, 1, *half, 0, encoded(chr(64+index)), 1, 0, ""])
    tokens.append(len(groups))
    for i, (label, parts, purpose, key) in enumerate(groups):
        color = [0.2, 0.9, 0.4] if not i else [0.2, 0.5, 1]
        tokens.extend([100+i, encoded(label), len(parts), *parts, 1, encoded(str(300+i)),
                       1, 0, *color, 1, i, 1, 1, 0, 4294967295, 1, 1, 1])
    tokens.append(len(groups))
    for i, (label, parts, purpose, key) in enumerate(groups):
        tokens.extend([300+i, encoded(label), encoded(purpose), 1, encoded(key)])
        if purpose == "water":
            tokens.extend([1, encoded("surface"), encoded("number"), encoded("3")])
        else:
            tokens.append(0)
    return "|".join(map(str, tokens + [0, 0, "end"]))


def scene(name, solids, boxes, groups):
    lines = ["blendity_scene 1", f'scene "{name}"', "volume_groups " + registry(boxes, groups)]
    for mesh, (owner, blocks) in enumerate(solids.items()):
        lines.append(f'mesh {mesh} "Baked {owner}" 0 {8*len(blocks)} {6*len(blocks)}')
        for x, y, z, X, Y, Z in blocks:
            for c in (z, Z):
                for a, b in ((x, y), (X, y), (X, Y), (x, Y)):
                    lines.append(f"v {a} {b} {c}")
        for i in range(len(blocks)):
            for face in ("0321", "4567", "0154", "1265", "2376", "3047"):
                lines.append("f 4 " + " ".join(str(i*8+int(v)) for v in face))
        lines.append("end")
    for mesh, owner in enumerate(solids):
        lines.extend([f'object {owner} 0 "Baked {owner}" 1',
                      "transform 0 0 0 0 0 0 1 1 1 1 0 0 0",
                      "component MeshFilter 1", f"  Mesh {mesh}", "end",
                      "component MeshRenderer 1", "end", "component Collider 1",
                      "  Shape 4", "  Fit_to_Mesh 0", "end", "end"])
    return "\n".join(lines) + "\n"


def check_path(boxes, groups, path, expected):
    events = []
    for i, (_, parts, _, _) in enumerate(groups):
        inside = False
        for tick, point in enumerate(path):
            hit = any(all(b[k] <= point[k] <= b[k+3] for k in range(3))
                      for part in parts for b in [boxes[part-1]["bounds"]])
            if hit != inside:
                events.append([tick, "200", str(100+i), "Enter" if hit else "Exit"])
            inside = hit
    if sorted(events) != sorted(expected):
        raise ValueError(f"Crossings {events} differ from {expected}")


def examples(root):
    mansion = json.loads((root / "mansion.json").read_text())
    solids = {}
    for owner, block in zip(mansion["solidOwners"], mansion["solids"]):
        solids.setdefault(owner, []).append(block)
    rooms = mansion["boxes"]
    groups = [("Gallery", [1, 3, 4], "trigger", "gallery"),
              ("Alarm", [2], "trigger", "alarm")]
    check_path(rooms, groups, mansion["actors"][0]["path"], mansion["expected"]["events"])
    yield "mansion", scene("Mansion", solids, rooms, groups)

    lobby = json.loads((root / "lobby.json").read_text())
    floor = {"10": [[0, -0.25, 0, 8, 0, 4]]}
    rooms = lobby["boxes"] + [dict(owner="10", part="3", bounds=[2, 0, 0, 6, 3, 4])]
    groups = [("Lobby", [1, 2], "trigger", "lobby"), ("Pool", [3], "water", "pool")]
    check_path(rooms, groups, lobby["actors"][0]["path"], lobby["expected"]["events"] +
               [[2, "200", "101", "Enter"], [6, "200", "101", "Exit"]])
    yield "underwater", scene("Underwater", floor, rooms, groups)

    gates = [dict(owner="10", part=str(i+1), bounds=[x, 0, 0, x+2, 4, 4])
             for i, x in enumerate((1, 5))]
    groups = [("West", [1], "checkpoint", "gate.west"), ("East", [2], "checkpoint", "gate.east")]
    check_path(gates, groups, [[x, 2, 2] for x in (0, 2, 4, 6, 8)],
               [[1, "200", "100", "Enter"], [2, "200", "100", "Exit"],
                [3, "200", "101", "Enter"], [4, "200", "101", "Exit"]])
    yield "checkpoints", scene("Checkpoints", floor, gates, groups)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fixtures", type=Path, default=HERE.parents[1] / "tests/fixtures/vg124")
    parser.add_argument("--write", action="store_true", help="regenerate shipped scenes")
    args = parser.parse_args()
    for name, contents in examples(args.fixtures):
        target = HERE / (name + ".scene")
        if args.write:
            target.write_bytes(contents.encode())
        if target.read_text() != contents:
            raise SystemExit(f"Unexpected scene contents in {target}")
        print(f"{name} geometry, records and point crossings match")
