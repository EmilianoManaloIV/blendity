# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate independent analytical fixtures. Never write to a source scene."""
import argparse
import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2] / "tests/fixtures/vg124"
# Immutable task 1006 baselines. Counts predate all group edits.
SOURCES = {
    "Northlight Exchange.scene": (68, 430, 41, 12,
        "cb2f24325733761f77b7bde37eda7680eceb5bf55564ea6e774946f7003b1778"),
    "Cross-Dock Freight.scene": (25, 643, 0, 0,
        "658ec3cd180f4aa14eeda295dff4a0e24901d742501f0a12ae84cb73bc13b38d"),
    "Festival Square.scene": (19, 151, 0, 12,
        "77f87c19cef8fbe68b079f6661176c02ec74f106b2322e6eb94d01ffa8989236"),
}


def room(x, y=0, z=0):
    return [x, y, z, x + 4, y + 4, z + 4]


def scene(name, bounds, groups, path, events, weights, owners=None):
    boxes = [dict(owner=str(owners[i] if owners else 10), part=str(i + 1), bounds=b)
             for i, b in enumerate(bounds)]
    return dict(name=name, boxes=boxes,
                groups=[dict(id=str(100 + i), parts=list(map(str, parts)))
                        for i, parts in enumerate(groups)],
                actors=[dict(id="200", path=path)],
                expected=dict(events=[[tick, "200", str(group), phase]
                                      for tick, group, phase in events],
                              weights=[["200", str(100 + i), w] for i, w in enumerate(weights)]))


def along_x(*xs):
    return [[x, 2, 2] for x in xs]


def shell(left, right, front, back):
    return [[left, -0.25, front, right, 0, back],
            [left, 4, front, right, 4.25, back],
            [left - 0.25, 0, front, left, 4, back],
            [right, 0, front, right + 0.25, 4, back],
            [left, 0, front - 0.25, right, 4, front],
            [left, 0, back, right, 4, back + 0.25]]


def mansion():
    result = scene("mansion", [room(x) for x in (0, 4.25, 8.5, 16)], [[1, 3, 4], [2]],
                   along_x(-1, 2, 6, 10, 14, 18, 21),
                   [(1, 100, "Enter"), (2, 100, "Exit"), (2, 101, "Enter"),
                    (3, 100, "Enter"), (3, 101, "Exit"), (4, 100, "Exit"),
                    (5, 100, "Enter"), (6, 100, "Exit")],
                   [[0, 1, 0, 1, 0, 1, 0], [0, 0, 1, 0, 0, 0, 0]], [10, 10, 10, 11])
    walls = shell(0, 12.5, 0, 4)
    # Open A-B doorway with lintel and a shut B-C partition.
    walls.extend([[4, 0, 0, 4.25, 4, 1], [4, 0, 3, 4.25, 4, 4],
                  [4, 3, 1, 4.25, 4, 3], [8.25, 0, 0, 8.5, 4, 4]])
    # Replace D's front wall with a high window.
    annex = shell(16, 20, 0, 4)
    annex[4:5] = [[16, 0, -0.25, 20, 2, 0], [16, 3, -0.25, 20, 4, 0],
                  [16, 2, -0.25, 17, 3, 0], [19, 2, -0.25, 20, 3, 0]]
    result.update(solids=walls + annex, solidOwners=["10"] * len(walls) + ["11"] * len(annex),
                  seeds=along_x(2, 6, 10, 18), labels=["A", "B", "C", "D"],
                  portal=[4, 0, 1, 4.25, 3, 3], alarmGroup="101",
                  variants=[
                      dict(name="baked", history=True),
                      dict(name="edited", history=True, remove=[1], review=["1", "2", "3"]),
                      dict(name="stripped", history=False),
                      dict(name="imported", history=False, merge=True),
                      dict(name="combined", history=False, merge=True, remove=[2], review=["1", "2"])])
    return result


def scenes():
    yield scene("lobby", [room(0), room(4)], [[1, 2]],
                along_x(-1, .5, 2, 3.75, 4, 4.25, 7.5, 9),
                [(1, 100, "Enter"), (7, 100, "Exit")], [[0, .5, 1, 1, 1, 1, .5, 0]])
    yield mansion()
    gap = scene("disconnected", [room(0), room(8)], [[1, 2]], along_x(-1, 2, 6, 10, 13),
                [(1, 100, "Enter"), (2, 100, "Exit"), (3, 100, "Enter"), (4, 100, "Exit")],
                [[0, 1, 0, 1, 0]])
    gap.update(solids=shell(0, 4, 0, 4) + shell(8, 12, 0, 4), seeds=along_x(2, 10))
    yield gap
    floors = scene("floors", [room(0), room(0, 4.25)], [[1], [2]],
                   [[2, y, 2] for y in (-1, 2, 4.125, 6, 10)],
                   [(1, 100, "Enter"), (2, 100, "Exit"), (3, 101, "Enter"), (4, 101, "Exit")],
                   [[0, 1, 0, 0, 0], [0, 0, 0, 1, 0]])
    floors.update(solids=shell(0, 4, 0, 4) + [[x, y+4.25, z, u, v+4.25, w]
                  for x, y, z, u, v, w in shell(0, 4, 0, 4)[1:]], seeds=[[2, 2, 2], [2, 6, 2]])
    yield floors
    ring = scene("courtyard", [[0, 0, 0, 12, 4, 4], [0, 0, 8, 12, 4, 12],
                               room(0, 0, 4), room(8, 0, 4)], [[1, 2, 3, 4]],
                 [[6, 2, z] for z in (-1, 2, 6, 10, 13)],
                 [(1, 100, "Enter"), (2, 100, "Exit"), (3, 100, "Enter"), (4, 100, "Exit")],
                 [[0, 1, 0, 1, 0]])
    ring["solids"] = shell(0, 12, 0, 12)[2:] + shell(4.25, 7.75, 4.25, 7.75)[2:]
    for box in ring["boxes"]:
        x, _, z, u, _, w = box["bounds"]
        ring["solids"].extend(shell(x, u, z, w)[:2])
    yield ring
    steps = scene("stairs", [[i, i*.25, 0, i+1, 4, 4] for i in range(8)], [range(1, 9)],
                  [[-1, 2, 2]] + [[i+.5, i*.25+.5, 2] for i in range(8)] + [[9, 2, 2]],
                  [(1, 100, "Enter"), (9, 100, "Exit")], [[0] + [.5]*8 + [0]])
    steps["solids"] = [[i, -1, 0, i+1, i*.25, 4] for i in range(8)]
    yield steps
    yield scene("stress", [room(8*(i%32), 0, 8*(i//32)) for i in range(1024)],
                [range(1, 1025)], [[-1, 2, 2], [2, 2, 2], [250, 2, 250], [254, 2, 250]],
                [(1, 100, "Enter"), (3, 100, "Exit")], [[0, 1, 1, 0]], range(1000, 2024))


def encode(data):
    return (json.dumps(data, sort_keys=True, indent=2) + "\n").encode("ascii")


def files():
    data = {s["name"] + ".json": encode(s) for s in scenes()}
    # Keep large workloads compact, one box per line.
    stress = json.loads(data["stress.json"])
    data["stress.json"] = (json.dumps(stress, sort_keys=True).replace('}, {', '},\n{') + '\n').encode()
    sources = {name: dict(owners=o, solids=b, triggers=t, meshes=m, sha256=h)
               for name, (o, b, t, m, h) in SOURCES.items()}
    hashes = {name: hashlib.sha256(raw).hexdigest() for name, raw in data.items()}
    data["manifest.json"] = encode(dict(version=1, files=hashes, sources=sources))
    # The native test can run from an arbitrary working directory.
    data["lobby.inc"] = b'R"vg(' + data["lobby.json"] + b')vg"\n'
    return data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--write", action="store_true")
    mode.add_argument("--check", action="store_true")
    parser.add_argument("--sources", type=Path)
    args = parser.parse_args()
    if args.sources:
        for name, record in SOURCES.items():
            path = args.sources / name
            if hashlib.sha256(path.read_bytes()).hexdigest() != record[-1]:
                raise ValueError(f"source hash mismatch: {path}")
        print("Verified 3 original source hashes")
    else:
        print("External sources skipped (supply --sources DIR)")
    for name, raw in files().items():
        path = ROOT / name
        if args.write:
            path.write_bytes(raw)
        elif path.read_bytes() != raw:
            raise ValueError(f"fixture mismatch: {path}")
    print("Wrote" if args.write else "Verified", "7 scenes and manifest")


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError) as error:
        raise SystemExit(str(error))
