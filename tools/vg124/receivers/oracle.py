# SPDX-License-Identifier: GPL-2.0-or-later
"""Independent point-actor traces for the 1009 metre-space box fixtures."""
import math
import re


def _array(value, label):
    if not isinstance(value, list):
        raise ValueError(f"{label} must be an array")
    return value


def _records(value, label):
    for record in _array(value, label):
        if not isinstance(record, dict):
            raise ValueError(f"{label} entries must be objects")
        yield record


def _id(value, label):
    if (not isinstance(value, str) or not re.fullmatch(r"[1-9][0-9]{0,19}", value)
            or int(value) > (1 << 64) - 1):
        raise ValueError(f"{label} must be a nonzero uint64 decimal string")
    return value


def _coordinates(value, size, label):
    values = _array(value, label)
    if len(values) != size or any(type(item) not in (int, float) for item in values):
        raise ValueError(f"{label} must contain {size} finite coordinates")
    try:
        coordinates = tuple(map(float, values))
    except OverflowError as error:
        raise ValueError(f"{label} contains an out-of-range coordinate") from error
    if not all(map(math.isfinite, coordinates)):
        raise ValueError(f"{label} must contain finite coordinates")
    return coordinates


def _subtract_rectangle(rectangle, cover):
    left, bottom, right, top = rectangle
    x0, y0, x1, y1 = cover
    x0, y0 = max(left, x0), max(bottom, y0)
    x1, y1 = min(right, x1), min(top, y1)
    if x0 >= x1 or y0 >= y1:
        yield rectangle
        return
    strips = ((left, bottom, x0, top), (x1, bottom, right, top),
              (x0, bottom, x1, y0), (x0, y1, x1, top))
    for strip in strips:
        if strip[0] < strip[2] and strip[1] < strip[3]:
            yield strip


def _boundary(boxes):
    for axis, u, v in ((0, 1, 2), (1, 0, 2), (2, 0, 1)):
        for box in boxes:
            for side in (0, 3):
                plane = box[axis + side]
                patches = [(box[u], box[v], box[u + 3], box[v + 3])]
                # A box extending across the outward side covers only its projected
                # overlap. Keep the uncovered part of the face, including its edges.
                for neighbor in boxes:
                    extends_outward = (
                        neighbor[axis] < plane <= neighbor[axis + 3] if side == 0 else
                        neighbor[axis] <= plane < neighbor[axis + 3]
                    )
                    if not extends_outward:
                        continue
                    coverage = (neighbor[u], neighbor[v], neighbor[u + 3], neighbor[v + 3])
                    patches = [strip for patch in patches
                               for strip in _subtract_rectangle(patch, coverage)]
                    if not patches:
                        break
                for patch in patches:
                    yield axis, u, v, plane, patch


def _face_distance(point, face):
    axis, u, v, plane, (left, bottom, right, top) = face
    return math.hypot(point[axis] - plane,
                      max(left - point[u], point[u] - right, 0),
                      max(bottom - point[v], point[v] - top, 0))


def expected(scene):
    """Return owners, ordered events, one-metre fade weights and unbound actions."""
    if not isinstance(scene, dict):
        raise ValueError("fixture must be an object")
    boxes = {}
    owners = set()
    for record in _records(scene.get("boxes"), "boxes"):
        part = _id(record.get("part"), "part ID")
        owner = _id(record.get("owner"), "owner ID")
        bounds = _coordinates(record.get("bounds"), 6, f"part {part} bounds")
        if part in boxes or any(bounds[i] >= bounds[i + 3] for i in range(3)):
            raise ValueError(f"duplicate part ID or degenerate bounds for part {part}")
        boxes[part] = bounds
        owners.add(owner)

    groups = {}
    for record in _records(scene.get("groups"), "groups"):
        group = _id(record.get("id"), "group ID")
        parts = [_id(part, "member part ID") for part in _array(record.get("parts"), "parts")]
        if group in groups or len(set(parts)) != len(parts):
            raise ValueError(f"duplicate group ID or member in group {group}")
        if any(part not in boxes for part in parts):
            raise ValueError(f"unknown member part in group {group}")
        regions = [boxes[part] for part in parts]
        groups[group] = regions, list(_boundary(regions))

    actors = {}
    for record in _records(scene.get("actors"), "actors"):
        actor = _id(record.get("id"), "actor ID")
        if actor in actors:
            raise ValueError(f"duplicate actor ID {actor}")
        actors[actor] = [_coordinates(point, 3, f"actor {actor} point")
                         for point in _array(record.get("path"), "path")]

    events = []
    weights = []
    for actor in sorted(actors, key=int):
        for group in sorted(groups, key=int):
            regions, boundary = groups[group]
            if not regions:
                continue
            samples = []
            occupied = False
            for tick, point in enumerate(actors[actor]):
                inside = any(all(box[i] <= point[i] <= box[i + 3] for i in range(3))
                             for box in regions)
                if inside != occupied:
                    events.append([tick, actor, group, "Enter" if inside else "Exit"])
                    occupied = inside
                samples.append(min(1, min(_face_distance(point, face) for face in boundary))
                               if inside else 0)
            weights.append([actor, group, samples])
    events.sort(key=lambda event: (event[0], int(event[2]), int(event[1])))
    return dict(owners=sorted(owners, key=int), events=events, weights=weights, actions=[])
