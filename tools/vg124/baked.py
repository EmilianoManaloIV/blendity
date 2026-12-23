# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the mansion and floors reference data with an independent cuboid oracle."""

import argparse
from bisect import bisect_right
from collections import deque
from itertools import product
import json
import math
from pathlib import Path


# The mansion recipe deliberately leaves a high opening in D's front wall.
# Test the raw aperture as well as the explicitly capped recovery input.
ANNEX_WINDOW = (17, 2, -0.25, 19, 3, 0)


def check(condition, message):
    if not condition:
        raise ValueError(message)


def valid_point(point, size):
    return (isinstance(point, (list, tuple)) and len(point) == size
            and all(type(value) in (int, float) and math.isfinite(value) for value in point))


def valid_bounds(bounds):
    return valid_point(bounds, 6) and all(bounds[i] < bounds[i + 3] for i in range(3))


class Occupancy:
    """Exact face connectivity on intervals split at every cuboid boundary."""

    def __init__(self, solids, targets):
        check(bool(solids) and all(map(valid_bounds, solids)), "invalid solid bounds")
        check(all(map(valid_bounds, targets)), "invalid target bounds")
        self.axes = []
        for axis in range(3):
            cuts = sorted({bounds[side] for bounds in solids + targets
                           for side in (axis, axis + 3)})
            self.axes.append([cuts[0] - 1, *cuts, cuts[-1] + 1])
        self.indices = [{coordinate: index for index, coordinate in enumerate(cuts)}
                        for cuts in self.axes]
        self.shape = tuple(len(cuts) - 1 for cuts in self.axes)
        self.solid = set().union(*(self.cells(bounds) for bounds in solids))

    def cells(self, bounds):
        intervals = [range(index[bounds[axis]], index[bounds[axis + 3]])
                     for axis, index in enumerate(self.indices)]
        return set(product(*intervals))

    def seed_cell(self, point):
        check(valid_point(point, 3), f"invalid seed {point}")
        cell = tuple(bisect_right(cuts, value) - 1 for cuts, value in zip(self.axes, point))
        check(all(0 <= i < n for i, n in zip(cell, self.shape)) and cell not in self.solid,
              f"seed {point} is outside the grid or inside a solid")
        return cell

    def flood(self, start):
        visited = {start}
        queue = deque([start])
        while queue:
            cell = queue.popleft()
            for axis, (index, length) in enumerate(zip(cell, self.shape)):
                for neighbor in (index - 1, index + 1):
                    if not 0 <= neighbor < length:
                        continue
                    candidate = (*cell[:axis], neighbor, *cell[axis + 1:])
                    if candidate not in self.solid and candidate not in visited:
                        visited.add(candidate)
                        queue.append(candidate)
        return visited


def inputs(scene):
    solids = scene["solids"]
    boxes = scene["boxes"]
    seeds = scene["seeds"]
    parts = [box["part"] for box in boxes]
    check(len(boxes) == len(seeds) and bool(parts) and len(set(parts)) == len(parts),
          "need one seed per distinct target part")
    targets = [box["bounds"] for box in boxes]
    return solids, targets, list(zip(parts, targets, seeds))


def recovery(scene, tag, solids, expected_review):
    _, targets, rooms = inputs(scene)
    grid = Occupancy(solids, targets)
    exterior = grid.flood((0, 0, 0))
    reviewed = []
    for part, bounds, seed in rooms:
        cell = grid.seed_cell(seed)
        if cell in exterior:
            reviewed.append(part)
        else:
            check(grid.flood(cell) == grid.cells(bounds),
                  f"{tag}: part {part} disagrees with its enclosed target cells")
    check(reviewed == expected_review,
          f"{tag}: exterior parts {reviewed}, expected {expected_review}")
    print(f"{tag}: {len(rooms) - len(reviewed)} exact enclosed regions, exterior review {reviewed}")


def variants(scene):
    solids, targets, rooms = inputs(scene)
    portal = scene["portal"]
    raw = Occupancy(solids, targets)
    exterior = raw.flood((0, 0, 0))
    raw_seeds = [raw.seed_cell(seed) for _, _, seed in rooms]
    check([part for (part, _, _), seed in zip(rooms, raw_seeds) if seed in exterior] == ["4"],
          "mansion: only D should reach the exterior through a raw opening")
    linked = raw.flood(raw_seeds[0])
    check([part for (part, _, _), seed in zip(rooms, raw_seeds) if seed in linked] == ["1", "2"],
          "mansion: open A/B portal should connect only A and B")
    # Prove the named opening is what produces the D leak, with the A/B portal still open.
    capped = Occupancy(solids + [ANNEX_WINDOW], targets)
    cap_exterior = capped.flood((0, 0, 0))
    check(all(capped.seed_cell(seed) not in cap_exterior for _, _, seed in rooms),
          "mansion: capping the high window should seal the annex")
    print("mansion/raw: A/B connected, D reaches exterior through the uncapped window")

    expected_modes = {
        "baked": (True, False),
        "edited": (True, False),
        "stripped": (False, False),
        "imported": (False, True),
        "combined": (False, True),
    }
    check(sorted(row["name"] for row in scene["variants"]) == sorted(expected_modes),
          "mansion: expected five distinct reference variants")
    check(len(scene["solidOwners"]) == len(solids) and set(scene["solidOwners"]) == {"10", "11"},
          "mansion: need both owners with one assignment per solid")
    for variant in scene["variants"]:
        name = variant["name"]
        check((variant["history"], variant.get("merge", False)) == expected_modes[name],
              f"mansion/{name}: unexpected history or owner composition")
        removed = variant.get("remove", [])
        check(len(removed) == len(set(removed))
              and all(type(index) is int and 0 <= index < len(solids) for index in removed),
              f"mansion/{name}: invalid removed solid indices")
        # History and owner remapping leave this geometric oracle unchanged.
        remaining = [solid for index, solid in enumerate(solids) if index not in removed]
        remaining.append(ANNEX_WINDOW)
        # The combined leak trace follows the raw A/B door. Test a temporary
        # portal separately to show its effect and that it cannot repair A.
        if name == "combined":
            uncapped_part = [rooms[0][0]]
            recovery(scene, "mansion/combined with portal", remaining + [portal], uncapped_part)
        else:
            remaining.append(portal)
        recovery(scene, f"mansion/{name}", remaining, variant.get("review", []))


def box_weight(point, bounds):
    # Each group here consists of pairwise separated boxes. A shared face
    # would need union-boundary distance and is rejected in trace().
    margin = min(min(point[i] - bounds[i], bounds[i + 3] - point[i]) for i in range(3))
    return max(0, min(1, margin))


def contains(point, bounds):
    return all(bounds[i] <= point[i] <= bounds[i + 3] for i in range(3))


def trace(scene):
    targets = {box["part"]: box["bounds"] for box in scene["boxes"]}
    events, weights = [], []
    groups = sorted(scene["groups"], key=lambda group: int(group["id"]))
    group_ids = [group["id"] for group in groups]
    check(len(group_ids) == len(set(group_ids)), f'{scene["name"]}: duplicate groups')
    for group in groups:
        boxes = [targets[part] for part in group["parts"]]
        check(bool(boxes), f'group {group["id"]}: empty trace group')
        for index, a in enumerate(boxes):
            for b in boxes[:index]:
                check(any(a[i + 3] < b[i] or b[i + 3] < a[i] for i in range(3)),
                      f'group {group["id"]}: oracle requires separated target boxes')
        for actor in scene["actors"]:
            samples, was_inside = [], False
            for tick, point in enumerate(actor["path"]):
                check(valid_point(point, 3), f'actor {actor["id"]}: invalid sample at tick {tick}')
                inside = any(contains(point, bounds) for bounds in boxes)
                if inside != was_inside:
                    events.append([tick, actor["id"], group["id"], "Enter" if inside else "Exit"])
                was_inside = inside
                samples.append(max(box_weight(point, bounds) for bounds in boxes))
            weights.append([actor["id"], group["id"], samples])
    events.sort(key=lambda event: (event[0], int(event[1]), int(event[2])))
    weights.sort(key=lambda row: (int(row[0]), int(row[1])))
    for field, actual in (("events", events), ("weights", weights)):
        expected = scene["expected"][field]
        check(actual == expected, f'{scene["name"]}: {field} {actual}, expected {expected}')
    print(f'{scene["name"]}: {len(events)} expected transitions and {len(weights)} weight traces')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fixtures", type=Path, required=True, help="directory of 1009 fixtures")
    args = parser.parse_args()
    for name in ("mansion", "floors"):
        path = args.fixtures / f"{name}.json"
        try:
            scene = json.loads(path.read_text(encoding="utf-8"))
            check(scene["name"] == name, "wrong fixture name")
            if name == "mansion":
                check(scene["labels"] == ["A", "B", "C", "D"], "unexpected mansion labels")
                labels = dict(zip((box["part"] for box in scene["boxes"]), scene["labels"]))
                membership = {group["id"]: [labels[part] for part in group["parts"]]
                              for group in scene["groups"]}
                check(membership.pop(scene["alarmGroup"]) == ["B"]
                      and list(membership.values()) == [["A", "C", "D"]],
                      "expected A/C/D environment and B-only alarm")
                variants(scene)
            else:
                solids, targets, _ = inputs(scene)
                check(len(targets) == 2 and tuple(targets[0][i] for i in (0, 2, 3, 5))
                      == tuple(targets[1][i] for i in (0, 2, 3, 5))
                      and targets[0][4] < targets[1][1], "expected two stacked duplicate floors")
                recovery(scene, "floors/stacked", solids, [])
            trace(scene)
        except (OSError, ValueError, KeyError, TypeError) as error:
            parser.exit(1, f"{path}: {error}\n")


if __name__ == "__main__":
    main()
