# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate or verify deterministic Auto Colliders reference inputs."""
import argparse
import hashlib
import json
import math
import sys
from collections import Counter
from itertools import product
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tests/fixtures/ac123"))
import reference


def _triangulate_polygon(points):
    """Clip ears from a simple counterclockwise polygon, retaining boundary vertices."""
    def turn(a, b, c):
        return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])

    remaining = list(range(len(points)))
    triangles = []
    while len(remaining) > 3:
        for index, current in enumerate(remaining):
            previous = remaining[index - 1]
            following = remaining[(index + 1) % len(remaining)]
            a, b, c = points[previous], points[current], points[following]
            if turn(a, b, c) <= 0:
                continue
            if any(
                turn(a, b, points[other]) >= 0
                and turn(b, c, points[other]) >= 0
                and turn(c, a, points[other]) >= 0
                for other in remaining
                if other not in (previous, current, following)
            ):
                continue
            triangles.append([previous, current, following])
            del remaining[index]
            break
        else:
            raise ValueError("fixture polygon cannot be triangulated")
    return triangles + [remaining]


def _loft(sections, axis=2):
    """Join matching counterclockwise outlines in ascending axis order.

    Each section is (axial position, outline), where the 2D coordinates
    correspond to the next two axes in cyclic XYZ order.
    """
    vertices = []
    count = len(sections[0][1])
    for position, outline in sections:
        for u, v in outline:
            vertex = [0, 0, 0]
            for offset, coordinate in enumerate((position, u, v)):
                vertex[(axis + offset) % 3] = coordinate
            vertices.append(vertex)

    triangles = [triangle[::-1] for triangle in _triangulate_polygon(sections[0][1])]
    for section in range(len(sections) - 1):
        offset = section * count
        for index in range(count):
            a = offset + index
            b = offset + (index + 1) % count
            triangles.extend(([a, b, b + count], [a, b + count, a + count]))
    offset = (len(sections) - 1) * count
    triangles.extend(
        [index + offset for index in triangle]
        for triangle in _triangulate_polygon(sections[-1][1])
    )
    return {"vertices": vertices, "triangles": triangles}


def _box_union(*boxes):
    """Mesh the exposed faces of a union of axis-aligned boxes.

    A box is (xmin, ymin, zmin, xmax, ymax, zmax). Split at every box plane
    so adjacent faces share indices even at a change of material coverage.
    """
    planes = [
        sorted({value for box in boxes for value in (box[axis], box[axis + 3])})
        for axis in range(3)
    ]
    occupied = set()
    for box in boxes:
        occupied.update(product(*(
            range(planes[axis].index(box[axis]), planes[axis].index(box[axis + 3]))
            for axis in range(3)
        )))

    indices = {}
    vertices = []
    triangles = []
    for cell in sorted(occupied):
        for axis in range(3):
            u, v = (axis + 1) % 3, (axis + 2) % 3
            for direction in (-1, 1):
                neighbor = list(cell)
                neighbor[axis] += direction
                if tuple(neighbor) in occupied:
                    continue
                corners = []
                for du, dv in ((0, 0), (1, 0), (1, 1), (0, 1)):
                    corner = list(cell)
                    corner[axis] += int(direction > 0)
                    corner[u] += du
                    corner[v] += dv
                    point = tuple(values[index] for values, index in zip(planes, corner))
                    if point not in indices:
                        indices[point] = len(vertices)
                        vertices.append(list(point))
                    corners.append(indices[point])
                if direction < 0:
                    corners.reverse()
                a, b, c, d = corners
                triangles.extend(([a, b, c], [a, c, d]))
    return {"vertices": vertices, "triangles": triangles}


def _door(width):
    factor = 2 if width % 2 else 1
    edge = width * factor // 2
    outer, depth, lintel, top = (value * factor for value in (1500, 100, 2100, 3000))
    mesh = _box_union(
        (-outer, 0, -depth, -edge, top, depth),
        (edge, 0, -depth, outer, top, depth),
        (-edge, lintel, -depth, edge, top, depth),
    )
    if factor == 2:
        mesh["scale"] = [1, 2]
    return mesh


def _wall_outline(half_width, top, opening):
    return [(-half_width, 0), *opening, (half_width, 0), (half_width, top), (-half_width, top)]


def _arch():
    # Round the 24 equal semicircle chords once, pinning the integer input.
    left_arc = [
        (-600, 1600), (-595, 1678), (-580, 1755), (-554, 1830),
        (-520, 1900), (-476, 1965), (-424, 2024), (-365, 2076),
        (-300, 2120), (-230, 2154), (-155, 2180), (-78, 2195),
    ]
    right_arc = [(-x, y) for x, y in reversed(left_arc)]
    opening = [(-600, 0), *left_arc, (0, 2200), *right_arc, (600, 0)]
    outline = _wall_outline(1500, 3000, opening)
    return _loft([(-100, outline), (100, outline)])


def _tunnel(low=False, sill=False):
    walls = [
        (-1400, 0, 0, -550, 2600, 6000),
        (550, 0, 0, 1400, 2600, 6000),
        (-550, 2100, 0, 550, 2600, 6000),
    ]
    if low:
        walls.append((-550, 1750, 2960, 550, 2100, 3040))
    if sill:
        walls.append((-550, 0, 1490, 550, 800, 1510))
    return _box_union(*walls)


def _table(include_near_leg=True):
    boxes = [(-900, 740, -500, 900, 800, 500)]
    for x, z in product((-820, 820), (-420, 420)):
        if include_near_leg or (x, z) != (820, -420):
            boxes.append((x - 50, 0, z - 50, x + 50, 740, z + 50))
    return _box_union(*boxes)


def _stair(extra_height):
    # The outline coordinates are y,z, with the extrusion in x.
    outline = [(0, 4400), (0, 0)]
    for step in range(8):
        height = 180 * (step + 1) + extra_height
        outline.extend(((height, 400 * step), (height, 400 * (step + 1))))
    outline.append((height, 4400))
    return _loft([(-800, outline), (800, outline)], axis=0)


def _ramp(height):
    outline = [(0, 4400), (0, 0), (height, 3200), (height, 4400)]
    return _loft([(-800, outline), (800, outline)], axis=0)


def _thin_wall():
    return _box_union(
        (-1800, 0, -6, -500, 2600, 6),
        (500, 0, -6, 1800, 2600, 6),
        (-500, 0, -6, 500, 950, 6),
        (-500, 1750, -6, 500, 2600, 6),
    )


def _sheet():
    # Keep one face of the window wall and place it on the median plane.
    wall = _thin_wall()
    vertices = []
    indices = {}
    for index, (x, y, z) in enumerate(wall["vertices"]):
        if z == 6:
            indices[index] = len(vertices)
            vertices.append([x, y, 0])
    triangles = [
        [indices[index] for index in face]
        for face in wall["triangles"]
        if all(index in indices for index in face)
    ]
    return {"vertices": vertices, "triangles": triangles}


def _cave():
    # Traverse the passage from its left floor edge over the roof to its right.
    aperture = [(-800, 0), (-800, 1700), (-500, 2300), (0, 2500),
                (500, 2300), (800, 1700), (800, 0)]
    return _loft([
        (z, _wall_outline(2400, 3200, [(x + center, y) for x, y in aperture]))
        for z, center in ((0, 0), (2000, 900), (4000, -900), (6000, 0))
    ])


def _prop(mirror=False):
    footprint = [(0, 0), (1600, 0), (1600, 400), (400, 400), (400, 1600), (0, 1600)]
    # The +Y extrusion takes z,x coordinates in counterclockwise order.
    outline = [(z, x) for x, z in reversed(footprint)]
    mesh = _loft([(0, outline), (1200, outline)], axis=1)
    for vertex in mesh["vertices"]:
        x, y, z = vertex
        if mirror:
            x = -x
        vertex[:] = [(4 * x - 3 * z) // 5, y, (3 * x + 4 * z) // 5]
    if mirror:
        mesh["triangles"] = [triangle[::-1] for triangle in mesh["triangles"]]
    return mesh


def _nested():
    solid = _box_union((-1000, 0, -1000, 1000, 2000, 1000))
    cavity = _box_union((-500, 500, -500, 500, 1500, 500))
    offset = len(solid["vertices"])
    solid["vertices"].extend(cavity["vertices"])
    solid["triangles"].extend(
        [i + offset for i in triangle[::-1]] for triangle in cavity["triangles"]
    )
    return solid


def geometry():
    """Return canonical fixture meshes in integer XYZ and zero-based triangles."""
    meshes = {
        f"door-{width}": _door(width)
        for width in (639, 640, 641, 659, 660, 661, 580, 650, 900)
    }
    meshes.update({
        "arch": _arch(),
        "tunnel": _tunnel(),
        "tunnel-low": _tunnel(low=True),
        "furniture": _table(),
        "stair": _stair(0),
        "stair-high": _stair(60),
        "ramp": _ramp(1440),
        "ramp-steep": _ramp(2240),
        "thin-wall": _thin_wall(),
        "sheet": _sheet(),
        "cave": _cave(),
        "prop": _prop(),
        "prop-mirror": _prop(mirror=True),
        "nested": _nested(),
        "degenerate": {
            "vertices": [[0, 0, 0], [100, 0, 0], [200, 0, 0]],
            "triangles": [[0, 1, 2]],
        },
    })
    return meshes


def permutation(length, seed):
    order = list(range(length))
    for index in range(length - 1, 0, -1):
        seed = (1664525 * seed + 1013904223) % 2**32
        target = seed % (index + 1)
        order[index], order[target] = order[target], order[index]
    return order


def bounds(mesh):
    numerator, denominator = mesh.get("scale", [1, 1])
    return [(min(axis) * numerator / denominator, max(axis) * numerator / denominator)
            for axis in zip(*mesh["vertices"])]


def floor_for(name, meshes, case):
    if name.startswith("building"):
        return (-6000, -100, -2000, 6000, 0, 13000)
    x, _, z = bounds(meshes[case["parts"][0]["mesh"]])
    points = [point for path in case["paths"] for point in path["points"]]
    xs, zs = zip(*points)
    return (math.floor(min(*x, *xs)) - 1000, -100, math.floor(min(*z, *zs)) - 1000,
            math.ceil(max(*x, *xs)) + 1000, 0, math.ceil(max(*z, *zs)) + 1000)


def inventory():
    meshes = geometry()
    meshes["connector"] = _box_union((800, 0, 9200, 2200, 1440, 10400))
    cases = reference.answers()
    floors = {}
    for name, case in cases.items():
        if case.get("geometry_only") or case.get("invalid"):
            continue
        box = floor_for(name, meshes, case)
        floor = floors.setdefault(box, f"floor-{len(floors)}")
        if floor not in meshes:
            meshes[floor] = _box_union(box)
        case["floor"] = floor
    for mesh in meshes.values():
        mesh["order"] = permutation(len(mesh["triangles"]), 1230933)
    manifest = dict(schema="ac123-fixtures/v1", units="mm", up="Y", handedness="right",
                    seeds=dict(triangles=1230933, instances=1230934), profile=reference.PROFILE,
                    instances=[dict(id=i, offset=[16000 * (i % 10), 0, 20000 * (i // 10)])
                               for i in range(100)],
                    order=permutation(100, 1230934), scene="building-100",
                    prototype="building-p10", edit=dict(id=37, replacement="building-wide"))
    return meshes, cases, manifest


def difference(a, b):
    return tuple(x - y for x, y in zip(a, b))


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def cross(a, b):
    x, y, z = a
    u, v, w = b
    return y*w - z*v, z*u - x*w, x*v - y*u


def inside(mesh, point):
    # Signed solid angle handles re-entrant corners and the reversed cavity shell.
    num, den = mesh.get("scale", [1, 1])
    vectors = [difference([x * num / den for x in vertex], point) for vertex in mesh["vertices"]]
    lengths = [math.sqrt(dot(v, v)) for v in vectors]
    total = 0.0
    for i, j, k in mesh["triangles"]:
        a, b, c = vectors[i], vectors[j], vectors[k]
        denominator = (lengths[i] * lengths[j] * lengths[k] + dot(a, b) * lengths[k]
                       + dot(b, c) * lengths[i] + dot(c, a) * lengths[j])
        total += 2 * math.atan2(dot(a, cross(b, c)), denominator)
    return total > 2 * math.pi


def triangle_distance(point, a, b, c):
    # The closest point projects into the face or onto one of its three edges.
    normal = cross(difference(b, a), difference(c, a))
    nearest = math.inf
    within = True
    for start, end in ((a, b), (b, c), (c, a)):
        edge = difference(end, start)
        delta = difference(point, start)
        if dot(cross(edge, delta), normal) < 0:
            within = False
        t = min(1, max(0, dot(delta, edge) / dot(edge, edge)))
        nearest = min(nearest, sum((x - t*y)**2 for x, y in zip(delta, edge)))
    if within:
        return abs(dot(difference(point, a), normal)) / math.sqrt(dot(normal, normal))
    return math.sqrt(nearest)


def signed_distance(mesh, point):
    num, den = mesh.get("scale", [1, 1])
    vertices = [[x * num / den for x in v] for v in mesh["vertices"]]
    distance = min(triangle_distance(point, vertices[i], vertices[j], vertices[k])
                   for i, j, k in mesh["triangles"])
    return -distance if inside(mesh, point) else distance


def nearest_surface(meshes, parts, point, cache):
    # Skip distant instances only when their bounds prove they cannot be nearer.
    nearest = math.inf
    for item in parts:
        name = item["mesh"]
        local = difference(point, item["offset"])
        if name not in cache:
            cache[name] = bounds(meshes[name])
        gaps = [max(lo - x, x - hi, 0) for (lo, hi), x in zip(cache[name], local)]
        if any(gaps) and max(gaps) >= nearest:
            continue
        key = name, local
        if key not in cache:
            cache[key] = signed_distance(meshes[name], local)
        nearest = min(nearest, cache[key])
    return nearest


def errors(meshes, case, cache=None):
    if cache is None:
        cache = {}
    num, den = case.get("scale", [1, 1])
    for key in ("solids", "voids"):
        for point in case[key]:
            distance = nearest_surface(meshes, case["parts"], point, cache)
            inset = case["insets_mm"]
            failed = distance > -inset["solid"] if key == "solids" else distance < inset["empty"]
            if failed:
                yield f"{key} witness {point}, signed distance {distance * num / den:g} mm"


def edges(poly):
    return zip(poly, poly[1:] + poly[:1])


def edge_face(start, end, face):
    """Distance to face interior over the interval projected inside its edges."""
    origin, b, c = face[:3]
    normal = cross(difference(b, origin), difference(c, origin))
    low, high = 0.0, 1.0
    for a, b in edges(face):
        inward = cross(normal, difference(b, a))
        first = dot(difference(start, a), inward)
        last = dot(difference(end, a), inward)
        if first < 0 and last < 0:
            return math.inf
        if first < 0:
            low = max(low, first / (first - last))
        if last < 0:
            high = min(high, first / (first - last))
    if low > high:
        return math.inf
    height = dot(difference(start, origin), normal)
    rate = dot(difference(end, start), normal)
    t = min(high, max(low, -height / rate)) if rate else low
    return abs(height + rate * t) / math.sqrt(dot(normal, normal))


def clamp(t):
    return min(1.0, max(0.0, t))


def edge_gap(a, b, c, d):
    # Minimize on the two lines, then clamp and re-project at segment endpoints.
    u, v, w = difference(b, a), difference(d, c), difference(a, c)
    uu, uv, vv = dot(u, u), dot(u, v), dot(v, v)
    uw, vw = dot(u, w), dot(v, w)
    det = uu * vv - uv * uv
    s = clamp((uv * vw - vv * uw) / det) if det > 0 else 0.0
    t = clamp((uv * s + vw) / vv)
    s = clamp((uv * t - uw) / uu)
    return math.sqrt(sum((x + s*y - t*z)**2 for x, y, z in zip(w, u, v)))


def sweep_gap(rectangle, triangle):
    # The moving capsule axis spans a convex quadrilateral. Closest features
    # are edge/face (including a crossing), or two finite edges.
    return min(min(edge_face(a, b, triangle) for a, b in edges(rectangle)),
               min(edge_face(a, b, rectangle) for a, b in edges(triangle)),
               min(edge_gap(a, b, c, d) for a, b in edges(rectangle)
                   for c, d in edges(triangle)))


def support_patches(region):
    """Expected top rectangles as X bounds, Z bounds and heights at both Z ends."""
    if region["kind"] == "box":
        left, _, start = region["minimum"]
        right, height, end = region["maximum"]
        yield left, right, start, end, height, height
        return
    half, run, rise = region["width"] // 2, region["run"], region["rise"]
    if region["kind"] == "ramp":
        yield -half, half, 0, run, 0, rise
    else:
        height = 0
        for index, step in enumerate(region["rises"]):
            height += step
            start = index * region["tread"]
            yield -half, half, start, start + region["tread"], height, height
    yield -half, half, run, run + region["landing"], rise, rise


def check_support(key, mesh, region):
    # Every upward triangle must belong to a design patch. Require the exact
    # projected area and paired interior edges so a hole cannot hide behind a
    # passing center probe or be compensated by duplicate coverage elsewhere.
    patches = list(support_patches(region))
    areas = [0] * len(patches)
    borders = [Counter() for _ in patches]
    num, den = mesh.get("scale", [1, 1])
    for indices in mesh["triangles"]:
        tri = [tuple(v * num / den for v in mesh["vertices"][i]) for i in indices]
        a, b, c = tri
        area2 = cross(difference(b, a), difference(c, a))[1]
        if area2 <= 0:
            continue
        for i, (left, right, start, end, low, high) in enumerate(patches):
            if all(left <= x <= right and start <= z <= end and
                   (y - low) * (end - start) == (z - start) * (high - low) for x, y, z in tri):
                areas[i] += area2
                borders[i].update(edges(tri))
                break
        else:
            raise ValueError(f"{key}: unexpected support triangle {indices}")
    for i, (left, right, start, end, _, _) in enumerate(patches):
        missing = (right - left) * (end - start) - areas[i] / 2
        if missing:
            raise ValueError(f"{key}: support patch {i} missing {missing:g} square mm")
        for (a, b), count in borders[i].items():
            if count == borders[i][b, a]:
                continue
            if not ((a[0] == b[0] and a[0] in (left, right)) or
                    (a[2] == b[2] and a[2] in (start, end))):
                raise ValueError(f"{key}: support gap at {a} to {b}")


def is_support(item, region):
    return region["kind"] in ("stair", "ramp") or item["mesh"] == "connector"


def obstacles(meshes, case):
    for item, region in zip(case["parts"], case["regions"]):
        if is_support(item, region):
            continue  # Traversed supports. Step and grade limits are checked separately.
        mesh = meshes[item["mesh"]]
        n, d = mesh.get("scale", [1, 1])
        verts = [tuple(x * n / d + offset for x, offset in zip(v, item["offset"]))
                 for v in mesh["vertices"]]
        for i, j, k in mesh["triangles"]:
            yield item["mesh"], (verts[i], verts[j], verts[k])


def swept_state(path, triangles, profile, padding, reverse):
    if profile["head_reserve"] != profile["side_reserve"]:
        raise ValueError("v1 sweep requires equal side and head reserves")
    radius = profile["radius"]
    limit = radius + profile["side_reserve"] + padding
    heights = path.get("support_y", [0] * len(path["points"]))
    feet = [(x, y, z) for (x, z), y in zip(path["points"], heights)]
    if reverse:
        feet.reverse()
    gap, feature = math.inf, "free space"
    for start, end in zip(feet, feet[1:]):
        rect = [(x, y + h, z) for h, pair in ((radius, (start, end)),
                                              (profile["height"] - radius, (end, start)))
                for x, y, z in pair]
        bounds_xyz = [(min(axis), max(axis)) for axis in zip(*rect)]
        for name, tri in triangles:
            if any(max(axis) < lo - limit - gap or min(axis) > hi + limit + gap
                   for axis, (lo, hi) in zip(zip(*tri), bounds_xyz)):
                continue
            clearance = sweep_gap(rect, tri) - limit
            if clearance < gap:
                gap, feature = clearance, name
    state = "blocked" if gap < -0.001 else "caution" if gap <= 0.001 else "clear"
    return state, feature, gap


def enclosing_part(meshes, case, path, profile):
    # Boundary distance alone cannot detect a whole sweep inside a closed solid.
    # If the axis ever leaves that solid, the swept surface crosses its boundary.
    x, z = path["points"][0]
    y = path.get("support_y", [0])[0] + profile["radius"]
    for item, region in zip(case["parts"], case["regions"]):
        if is_support(item, region):
            continue
        mesh = meshes[item["mesh"]]
        point = difference((x, y, z), item["offset"])
        if all(lo < value < hi for (lo, hi), value in zip(bounds(mesh), point)) and inside(mesh, point):
            return item["mesh"], signed_distance(mesh, point)
    return None


def check_assembly(name, case):
    # Pin case-frame placements independently of the generator. Local surface
    # checks alone cannot detect a complete but misplaced landing or ramp.
    wide = name == "building-wide"
    required = [
        ("door-900" if wide else "door-650", [0, 0, 0]),
        ("arch", [0, 0, 3000]), ("stair", [0, 0, 6000]), ("ramp", [3000, 0, 6000]),
        ("furniture", [-3000, 0, 1200]), ("furniture", [-3000, 0, 4400]),
        ("furniture", [3000, 0, 1200]), ("furniture", [3000, 0, 4400]),
        ("connector", [0, 0, 0]),
    ]
    if len(case["parts"]) != len(required) or len(case["regions"]) != len(required):
        raise ValueError(f"{name}: incomplete assembly")
    for item, (mesh, origin) in zip(case["parts"], required):
        if item["mesh"] != mesh or item["offset"] != origin:
            raise ValueError(f"{name}: {mesh} placement expected {origin}, got {item}")
    walk = case["paths"][0]
    stations = [[0, -1200], [0, 0], [0, 3000], [0, 6000], [0, 10000],
                [3000, 10000], [3000, 9200], [3000, 6000], [3000, 5500]]
    heights = [0, 0, 0, 0, 1440, 1440, 1440, 0, 0]
    if (walk["points"], walk["support_y"]) not in ((stations, heights), (stations[::-1], heights[::-1])):
        raise ValueError(f"{name}: unexpected building support stations")


def check_paths(name, meshes, case):
    if case.get("invalid"):
        return
    if name.startswith("building"):
        check_assembly(name, case)
    for item, region in zip(case["parts"], case["regions"]):
        if is_support(item, region):
            check_support(item["mesh"], meshes[item["mesh"]], region)
    if "floor" in case:
        floor = case["floor"]
        box = floor_for(name, meshes, case)
        check_support(floor, meshes[floor], dict(kind="box", minimum=box[:3], maximum=box[3:]))
    triangles = list(obstacles(meshes, case))
    for index, path in enumerate(case["paths"]):
        profile = {**reference.PROFILE, **path.get("profile", {})}
        enclosed = enclosing_part(meshes, case, path, profile)
        for reverse in (False, True):
            state, feature, gap = swept_state(path, triangles, profile, case["padding_mm"], reverse)
            if enclosed:
                feature, depth = enclosed
                gap = depth - profile["radius"] - profile["side_reserve"] - case["padding_mm"]
                state = "blocked"
            if path.get("motion") == "step":
                step_gap = profile["max_step"] - max(case["regions"][0]["rises"])
                if step_gap < 0:
                    state, feature, gap = "blocked", "riser", step_gap
            if path.get("motion") == "tangent":
                surface = case["regions"][0]
                slope_gap = surface["run"] * math.tan(math.radians(profile["max_slope_degrees"])) - surface["rise"]
                if slope_gap < 0:
                    state, feature, gap = "blocked", "grade", slope_gap
            if state != path["state"]:
                num, den = case.get("scale", [1, 1])
                gap = gap * num / den
                direction = "reverse" if reverse else "forward"
                raise ValueError(f"{name} path {index} {direction}: {feature} reserve {gap:g} mm, "
                                 f"{state} expected {path['state']}")


def verify(meshes, cases):
    cache = {}
    for name, case in cases.items():
        for issue in errors(meshes, case, cache):
            raise ValueError(f"{name}: {issue}")
        check_paths(name, meshes, case)
        if "width_mm" in case:
            mesh = meshes[case["parts"][0]["mesh"]]
            n, d = mesh.get("scale", [1, 1])
            half = min(abs(x) for x, _, _ in mesh["vertices"] if x)
            if 2 * half * n != case["width_mm"] * d:
                raise ValueError(f"{name}: measured opening width {2 * half * n / d:g} mm")


def negative_controls(meshes, cases):
    controls = [
        ("thin-wall", _box_union((-1800, 0, -6, 1800, 2600, 6)), "voids"),
        ("furniture", _table(False), "solids"),
        ("prop", _box_union((-960, 0, 0, 1280, 1200, 1520)), "voids"),
        ("tunnel-low", meshes["tunnel"], "solids"),
    ]
    for key, bad, kind in controls:
        if not any(issue.startswith(kind) for issue in errors({key: bad}, cases[key])):
            raise ValueError(f"undetected mutation: {key}")
    # A high centerline ray misses this sill. Require the full sweep to find it.
    tunnel = cases["tunnel"]
    triangles = list(obstacles({"tunnel": _tunnel(sill=True)}, tunnel))
    for reverse in (False, True):
        state, feature, gap = swept_state(tunnel["paths"][0], triangles, reference.PROFILE, 0, reverse)
        if state != "blocked" or feature != "tunnel" or gap != -320:
            raise ValueError(f"undetected sill: {state} at {gap:g} mm")
    # The adult crown crosses the beam between two clear endpoints.
    stations = (-800, 3000, 6800)
    for key, expected in [("tunnel-low", [False, True, False]), ("tunnel", [False] * 3)]:
        hits = [inside(meshes[key], (0, 1790, z)) for z in stations]
        if hits != expected:
            raise ValueError(f"{key}: beam control {hits}")


def encode(value):
    return (json.dumps(value, sort_keys=True, separators=(",", ":"), allow_nan=False) + "\n").encode()


def files():
    meshes, cases, manifest = inventory()
    verify(meshes, cases)
    data = {"meshes.json": encode(meshes), "expectations.json": encode(cases)}
    manifest["sha256"] = {key: hashlib.sha256(value).hexdigest() for key, value in data.items()}
    data["manifest.json"] = encode(manifest)
    return data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    action = parser.add_mutually_exclusive_group(required=True)
    action.add_argument("--generate", type=Path)
    action.add_argument("--check", type=Path)
    action.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    try:
        if args.self_test:
            meshes, cases, _ = inventory()
            verify(meshes, cases)
            negative_controls(meshes, cases)
            print(f"{len(cases)} cases, {len(meshes)} meshes, five negative controls passed")
            return
        data = files()
        folder = args.generate or args.check
        if args.generate:
            folder.mkdir(parents=True, exist_ok=True)
            if any(folder.iterdir()):
                raise ValueError("choose a new or empty output directory")
            for name, payload in data.items():
                with (folder / name).open("xb") as output:
                    output.write(payload)
        if set(p.name for p in folder.iterdir()) != set(data):
            raise ValueError("inventory mismatch")
        for name, payload in data.items():
            if (folder / name).read_bytes() != payload:
                raise ValueError(f"{name} differs from canonical fixture bytes")
        print("Verified manifest SHA-256", hashlib.sha256(data["manifest.json"]).hexdigest())
    except (OSError, ValueError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
