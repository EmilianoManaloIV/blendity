# SPDX-License-Identifier: GPL-2.0-or-later
"""Check normalized patterned-room geometry and displayed pixels on four receivers."""

import argparse
from collections import Counter, defaultdict, deque
from copy import deepcopy
from functools import lru_cache
import hashlib
import json
import math
from pathlib import Path
import re
import sys


RENDERERS = {
    "unity": ("built-in", "urp", "hdrp", "vrchat-compatible", "vrchat-absent",
              "vrchat-mismatched"),
    "unreal": ("static", "dynamic"),
    "godot": ("forward+", "mobile", "compatibility"),
    "blender": ("cycles", "eevee"),
}
ACTIONS = ("ceiling-only", "wall-drag", "late-bake-after-undo", "moved-light")
GEOMETRY = ("editable-blockout", "baked-blockout", "joined-blockout", "ngons",
            "uv-seams", "holes", "split-normals", "mirrored-scale",
            "nonuniform-scale", "array-modifier", "curve-modifier", "instancing",
            "changed-topology")
PHASES = ("baseline", "edit", "save", "reconnect", "restart")
SURFACES = {"ceiling", "wall", "floor"}
GEOMETRY_TOLERANCE = 5e-5
ROOM_SCENE = Path(__file__).resolve().parents[3] / "examples/artist126/room/room.scene"
ROOM_SURFACES = ("floor", "wall", "ceiling", "exterior", "stair")


def require(condition, message):
    if not condition:
        raise ValueError(message)


def fields(value, names, path):
    require(isinstance(value, dict) and value.keys() == set(names.split()),
            f"{path}: expected fields {names}")
    return value


def string(value):
    return isinstance(value, str) and bool(value.strip())


def digest(value, length=64):
    return isinstance(value, str) and re.fullmatch(f"[0-9a-f]{{{length}}}", value)


def natural(value):
    return type(value) is int and value >= 0


def finite(value):
    return type(value) in (int, float) and math.isfinite(value)


def vector(value, width):
    return isinstance(value, list) and len(value) == width and all(map(finite, value))


def read_geometry(raw, path):
    require(isinstance(raw, list) and raw, f"{path}: expected triangles")
    triangles = defaultdict(list)
    for index, triangle in enumerate(raw):
        item = f"{path}[{index}]"
        fields(triangle, "object face surface slot material corners", item)
        identity = tuple(triangle[key] for key in ("object", "face", "surface", "slot", "material"))
        require(all(map(string, identity[:3] + identity[4:])) and natural(identity[3]),
                f"{item}: invalid object, face, surface, slot or material identity")
        corners = triangle["corners"]
        require(isinstance(corners, list) and len(corners) == 3, f"{item}: expected three corners")
        attributes = []
        for corner in corners:
            fields(corner, "position normal uv0 uv1", item)
            require(all(vector(corner[key], width) for key, width in
                        (("position", 3), ("normal", 3), ("uv0", 2), ("uv1", 2))),
                    f"{item}: invalid position, split normal or corner UV")
            attributes.append(tuple(corner["position"] + corner["normal"] +
                                    corner["uv0"] + corner["uv1"]))
        triangles[identity].append(tuple(attributes))
    require(SURFACES <= {identity[2] for identity in triangles},
            f"{path}: ceiling, wall and floor geometry required")
    # A receiver may emit a face in several triangles, but each face has one binding.
    bindings = {}
    slots = {}
    for (obj, face, surface, slot, material) in triangles:
        assignment = (surface, slot, material)
        require(bindings.setdefault((obj, face), assignment) == assignment and
                slots.setdefault((obj, slot), material) == material,
                f"{path}: ambiguous face or slot binding on {obj}/{face}")
    return triangles


def cross(a, b, c):
    u = tuple(y - x for x, y in zip(a, b))
    v = tuple(y - x for x, y in zip(a, c))
    return (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2],
            u[0] * v[1] - u[1] * v[0])


@lru_cache(maxsize=1)
def editable_room():
    # Read only the checked-in cache and its identity-transform renderer.
    lines = ROOM_SCENE.read_text(encoding="utf-8").splitlines()
    start = lines.index('mesh 0 "Editable Room Cache" 1 32 22')
    mesh = lines[start + 1:lines.index("end", start)]
    owner = lines.index('object 10 0 "Editable Room" 1')
    require(lines[owner + 1:owner + 7] == [
        "transform 0 0 0 0 0 0 1 1 1 1 0 0 0", "component MeshFilter 1", "Mesh 0",
        "end", "component MeshRenderer 1", "Materials 6 0 1 2 3 4 -1"
    ], "unexpected editable room source renderer")
    require('material 2 "Assets/room/materials/Office Ceiling.mat"' in lines,
            "unexpected editable room source material 2")
    vertices = [tuple(map(float, line.split()[1:])) for line in mesh if line.startswith("v ")]
    require(len(vertices) == 32 and all(len(v) == 3 and all(map(finite, v)) for v in vertices),
            "invalid editable room source vertices")
    faces = []
    for line in mesh:
        if not line.startswith("f "):
            continue
        arity, *indices = map(int, line.split()[1:])
        expected = 8 if len(faces) in (12, 13) else 4
        require(arity == expected == len(indices) == len(set(indices))
                and all(0 <= i < len(vertices) for i in indices),
                "invalid editable room source face indices or arity")
        faces.append(indices)
    uvs = iter(tuple(map(float, line.split()[1:])) for line in mesh if line.startswith("t "))
    slots = [int(line[2:]) for line in mesh if line.startswith("g ")]
    require(slots == [3] * 6 + [0, 2] + [1] * 4 + [4] * 10 and len(faces) == len(slots),
            "unexpected editable room source faces")
    source = {}
    for face, (indices, slot) in enumerate(zip(faces, slots)):
        identity = ("10", str(face), ROOM_SURFACES[slot], slot, str(slot))
        corners = tuple((vertices[i], uv) for i, uv in zip(indices, uvs))
        require(len(corners) == len(indices)
                and all(len(uv) == 2 and all(map(finite, uv)) for _, uv in corners),
                "invalid editable room source UV0")
        if face == 7:
            require(all(uv == (-point[0], point[2]) for point, uv in corners),
                    "invalid editable room source Office Ceiling UV0")
        normal = cross(corners[0][0], corners[1][0], corners[-1][0])
        source[identity] = corners, normal
    require(next(uvs, None) is None, "extra editable room source UV0")
    return source


def source_corner(corner, corners, path):
    for index, (position, uv) in enumerate(corners):
        if all(abs(corner[i] - value) <= GEOMETRY_TOLERANCE for i, value in enumerate(position)):
            require(all(abs(corner[i + 6] - value) <= GEOMETRY_TOLERANCE
                        for i, value in enumerate(uv)), f"{path}: source UV0 differs at {position}")
            return index
    raise ValueError(f"{path}: position {corner[:3]} is not a source corner")


def check_editable_room(geometry, path):
    source = editable_room()
    require(geometry.keys() == source.keys(),
            f"{path}: editable room 10 source face, surface, slot or material identities differ")
    for identity, (corners, normal) in source.items():
        face_path = f"{path}: editable room 10 face {identity[1]}"
        triangles = geometry[identity]
        require(len(triangles) == len(corners) - 2, f"{face_path}: wrong source triangle count")
        edges = Counter()
        for triangle in triangles:
            indices = tuple(source_corner(corner, corners, face_path) for corner in triangle)
            if identity[1] == "7":
                require(all(abs(c[6] + c[0]) <= GEOMETRY_TOLERANCE
                            and abs(c[7] - c[2]) <= GEOMETRY_TOLERANCE for c in triangle),
                        f"{face_path}: Office Ceiling UV0 must follow (-X, +Z)")
            # Measurement noise must not give collinear source corners a positive area.
            source_area = cross(*(corners[i][0] for i in indices))
            require(sum(a * b for a, b in zip(source_area, normal)) > 0,
                    f"{face_path}: collapsed or reversed source triangle")
            area = cross(*(corner[:3] for corner in triangle))
            require(len(set(indices)) == 3 and sum(a * b for a, b in zip(area, normal)) > 0,
                    f"{face_path}: collapsed or reversed source triangle")
            edges.update(zip(indices, indices[1:] + indices[:1]))
        # Interior diagonals occur once in each direction. Only the original
        # wound perimeter may remain, including the recesses in the stair profile.
        boundary = Counter((i, (i + 1) % len(corners)) for i in range(len(corners)))
        reverse = Counter({(b, a): count for (a, b), count in edges.items()})
        require(edges - reverse == boundary, f"{face_path}: source boundary differs")


def triangles_match(first, second):
    # A cyclic shift preserves winding and keeps all four attributes on their corner.
    return any(
        all(abs(left - right) <= GEOMETRY_TOLERANCE
            for index, corner in enumerate(first)
            for left, right in zip(corner, second[(index + shift) % 3]))
        for shift in range(3)
    )


def same_triangles(expected, actual):
    if len(expected) != len(actual):
        return False
    # Exact matches are common. Compare inexact rows with a one-to-one assignment
    # so repeated triangles and overlapping tolerance intervals retain multiplicity.
    if sorted(expected) == sorted(actual):
        return True
    edges = [[j for j, triangle in enumerate(actual) if triangles_match(source, triangle)]
             for source in expected]
    matches = {}
    for start in range(len(expected)):
        queue = deque([start])
        incoming = {start: None}
        previous = {}
        while queue:
            source = queue.popleft()
            free = next((target for target in edges[source] if target not in matches), None)
            if free is not None:
                previous[free] = source
                while free is not None:
                    source = previous[free]
                    matches[free] = source
                    free = incoming[source]
                break
            for target in edges[source]:
                owner = matches[target]
                if owner not in incoming:
                    incoming[owner] = target
                    previous[target] = source
                    queue.append(owner)
        else:
            return False
    return True


def compare_geometry(expected, actual, path):
    require(expected.keys() == actual.keys(), f"{path}: face, slot or material identities differ")
    for identity, reference in expected.items():
        require(same_triangles(reference, actual[identity]),
                f"{path}: oriented triangles, normals or UVs differ for {identity}")


def read_pixels(raw, surfaces, path):
    require(isinstance(raw, list) and raw, f"{path}: expected displayed pixels")
    pixels = {}
    coordinates = set()
    different = set()
    for sample in raw:
        fields(sample, "surface xy rgba flat", path)
        surface = sample["surface"]
        xy = sample["xy"]
        require(string(surface) and surface in surfaces and isinstance(xy, list)
                and len(xy) == 2 and all(map(natural, xy)), f"{path}: invalid sample location")
        for key in ("rgba", "flat"):
            value = sample[key]
            require(isinstance(value, list) and len(value) == 4
                    and all(natural(channel) and channel <= 255 for channel in value),
                    f"{path}: {key} must contain four byte channels")
        location = (surface, *xy)
        require(tuple(xy) not in coordinates, f"{path}: duplicate sample {location}")
        coordinates.add(tuple(xy))
        pixels[location] = (sample["rgba"], sample["flat"])
        if sample["rgba"] != sample["flat"]:
            different.add(surface)
    require(different == surfaces, f"{path}: each surface needs a sample distinct from flat control")
    return pixels


def read_snapshot(snapshot, source_hashes, path, editable=False):
    fields(snapshot, "revision frame_revision geometry_revision source_hashes geometry view pixels",
           path)
    revision = snapshot["revision"]
    require(natural(revision) and revision == snapshot["frame_revision"] ==
            snapshot["geometry_revision"] and natural(snapshot["frame_revision"]) and
            natural(snapshot["geometry_revision"]),
            f"{path}: geometry and displayed frame must both be at the final revision")
    require(snapshot["source_hashes"] == source_hashes, f"{path}: source hashes changed")
    view = fields(snapshot["view"], "camera exposure color_transform lighting", f"{path}.view")
    require(finite(view["exposure"]) and all(string(view[key]) for key in
            ("camera", "color_transform", "lighting")), f"{path}: invalid render settings")
    geometry = read_geometry(snapshot["geometry"], f"{path}.geometry")
    if editable:
        check_editable_room(geometry, path)
    surfaces = SURFACES if editable else {identity[2] for identity in geometry}
    pixels = read_pixels(snapshot["pixels"], surfaces, f"{path}.pixels")
    return geometry, pixels


def compare_snapshot(reference, observed, wanted, actual, path):
    require(reference["revision"] == observed["revision"], f"{path}: wrong final revision")
    require(reference["view"] == observed["view"], f"{path}: unmatched render settings")
    compare_geometry(wanted[0], actual[0], path)
    require(wanted[1].keys() == actual[1].keys(), f"{path}: displayed sample locations differ")
    for location, sample in wanted[1].items():
        require(sample == actual[1][location], f"{path}: RGBA or flat control differs at {location}")


def by_surface(items, surface, exclude=False):
    return {key: value for key, value in items.items() if (key[2] == surface) != exclude}


def without_material(geometry):
    return {identity[:4]: triangles for identity, triangles in geometry.items()}


def positions_only(geometry):
    return {
        identity: [
            tuple(corner[:3] for corner in triangle)
            for triangle in triangles
        ]
        for identity, triangles in geometry.items()
    }


def check_action(scenario, baseline, edited, old_view, new_view, path):
    before, old_pixels = baseline
    after, new_pixels = edited
    require(old_view == new_view or (scenario == "moved-light" and
            all(old_view[key] == new_view[key] for key in ("camera", "exposure", "color_transform"))),
            f"{path}: render settings changed outside the moved-light action")
    if scenario == "ceiling-only":
        compare_geometry(without_material(before), without_material(after), path)
        compare_geometry(by_surface(before, "ceiling", True), by_surface(after, "ceiling", True), path)
        require(before.keys() != after.keys(), f"{path}: ceiling material must change")
        require(old_pixels.keys() == new_pixels.keys(), f"{path}: unmatched ceiling edit sample locations")
        require(all(old_pixels[key] == new_pixels[key] for key in old_pixels if key[0] != "ceiling")
                and any(old_pixels[key][0] != new_pixels[key][0]
                        for key in old_pixels if key[0] == "ceiling"),
                f"{path}: ceiling edit must change ceiling pixels only")
    elif scenario == "wall-drag":
        compare_geometry(by_surface(before, "wall", True), by_surface(after, "wall", True), path)
        require(before.keys() == after.keys(), f"{path}: wall drag changed face or slot identities")
        old_positions = positions_only(by_surface(before, "wall"))
        new_positions = positions_only(by_surface(after, "wall"))
        require(any(not same_triangles(triangles, new_positions[key])
                    for key, triangles in old_positions.items()), f"{path}: wall did not move")
    elif scenario in ("late-bake-after-undo", "moved-light"):
        compare_geometry(before, after, path)
        require(old_pixels.keys() == new_pixels.keys(), f"{path}: sample locations changed")
        if scenario == "late-bake-after-undo":
            require(old_pixels == new_pixels, f"{path}: Undo did not restore displayed pixels")
        else:
            require(old_view["lighting"] != new_view["lighting"] and
                    any(old_pixels[key][0] != new_pixels[key][0] for key in old_pixels),
                    f"{path}: moved light must change the lighting and displayed pixels")
    elif scenario == "editable-blockout":
        compare_geometry(before, after, path)
        require(old_pixels.keys() == new_pixels.keys() and
                any(old_pixels[key][0] != new_pixels[key][0] for key in old_pixels),
                f"{path}: editable material edit needs a visible change at matched samples")
    elif scenario == "changed-topology":
        old_count = sum(map(len, before.values()))
        new_count = sum(map(len, after.values()))
        require(old_count != new_count, f"{path}: topology fixture must change triangle count")


def check_row(row, source_hashes, path):
    phases = fields(row["phases"], " ".join(PHASES), f"{path}.phases")
    observations = {}
    references = {}
    revisions = []
    for phase in PHASES:
        location = f"{path}.{phase}"
        step = fields(phases[phase], "reference observed", location)
        reference = step["reference"]
        observed = step["observed"]
        editable = row["scenario"] == "editable-blockout"
        expected = read_snapshot(reference, source_hashes, f"{location}.reference", editable)
        actual = read_snapshot(observed, source_hashes, f"{location}.observed", editable)
        compare_snapshot(reference, observed, expected, actual, location)
        observations[phase] = actual
        references[phase] = expected
        revisions.append(reference["revision"])
    require(revisions[0] < revisions[1] and revisions[1:] == [revisions[1]] * 4,
            f"{path}: save, reconnect and restart must retain the final edit revision")
    edited = phases["edit"]["reference"]
    check_action(row["scenario"], references["baseline"], references["edit"],
                 phases["baseline"]["reference"]["view"], edited["view"], path)
    for phase in PHASES[2:]:
        compare_snapshot(edited, phases[phase]["reference"], references["edit"],
                         references[phase], f"{path}.{phase} persisted reference")
        # Comparing through a moving reference alone can compound the tolerance.
        compare_snapshot(edited, phases[phase]["observed"], references["edit"],
                         observations[phase], f"{path}.{phase} final target")
        compare_snapshot(phases["edit"]["observed"], phases[phase]["observed"],
                         observations["edit"], observations[phase], f"{path}.{phase} persisted result")
    stale = row["late_bake"]
    if row["scenario"] == "late-bake-after-undo":
        fields(stale, "revision arrived_after_undo", f"{path}.late_bake")
        require(natural(stale["revision"]) and revisions[0] < stale["revision"] < revisions[1]
                and stale["arrived_after_undo"] is True,
                f"{path}: missing rejected bake from between baseline and Undo")
    else:
        require(stale is None, f"{path}: unexpected late-bake event")
    return tuple(revisions), (references["baseline"][0], references["edit"][0])


def check(capture):
    fields(capture, "version kind fixture candidate source_hashes rows", "capture")
    require(type(capture["version"]) is int and capture["version"] == 1
            and capture["fixture"] == "patterned-room"
            and capture["kind"] in ("native", "synthetic")
            and digest(capture["candidate"], 40), "invalid schema, fixture, evidence kind or candidate")
    source_hashes = capture["source_hashes"]
    require(isinstance(source_hashes, dict) and source_hashes
            and all(string(key) and digest(value) for key, value in source_hashes.items()),
            "source_hashes: expected input texture IDs and SHA-256 hashes")
    rows = capture["rows"]
    require(isinstance(rows, list) and rows, "rows: expected receiver observations")
    required = {(mode, engine, renderer, scenario)
                for mode in ("independent", "simultaneous")
                for engine, renderers in RENDERERS.items()
                for renderer in renderers for scenario in ACTIONS + GEOMETRY}
    seen = set()
    receivers = set()
    independent_sessions = set()
    cohorts = defaultdict(dict)
    cohort_geometry = defaultdict(list)
    for index, row in enumerate(rows):
        path = f"rows[{index}]"
        fields(row, "engine renderer scenario mode session receiver_session receiver_version "
                    "build reference_evidence observed_evidence late_bake phases", path)
        key = tuple(row[field] for field in ("mode", "engine", "renderer", "scenario"))
        require(all(map(string, key)) and key in required, f"{path}: unknown matrix combination")
        mode, engine, _, scenario = key
        path += f" ({'/'.join(key)})"
        require(all(string(row[field]) for field in ("session", "receiver_session", "receiver_version",
                    "reference_evidence", "observed_evidence")) and digest(row["build"]),
                f"{path}: missing capture provenance")
        require(row["reference_evidence"] != row["observed_evidence"],
                f"{path}: reference and receiver evidence must be separate")
        session = row["session"]
        receiver = row["receiver_session"]
        require(receiver not in receivers, f"{path}: duplicate receiver session")
        receivers.add(receiver)
        if mode == "independent":
            require(key not in seen and session not in independent_sessions,
                    f"{path}: duplicate independent row or session")
            independent_sessions.add(session)
        else:
            require(engine not in cohorts[session], f"{path}: duplicate engine in simultaneous session")
        revisions, geometry = check_row(row, source_hashes, path)
        if mode == "simultaneous":
            cohorts[session][engine] = scenario, revisions
            for other in cohort_geometry[session]:
                for reference, current in zip(other, geometry):
                    compare_geometry(reference, current, f"{path} simultaneous world geometry")
            cohort_geometry[session].append(geometry)
            if len(cohorts[session]) == len(RENDERERS):
                del cohort_geometry[session]
        seen.add(key)
    require(not (independent_sessions & cohorts.keys()), "independent and simultaneous sessions overlap")
    for session, members in cohorts.items():
        require(members.keys() == RENDERERS.keys() and len(set(members.values())) == 1,
                f"{session}: simultaneous session needs all four engines on the same scenario and revisions")
    missing = required - seen
    require(not missing, f"missing matrix rows ({len(missing)}): {', '.join('/'.join(key) for key in sorted(missing)[:8])}")


def unique_fields(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, f"duplicate JSON field {key}")
        result[key] = value
    return result


def json_float(value):
    result = float(value)
    require(math.isfinite(result), f"nonfinite JSON number {value}")
    return result


def fixture_room():
    # Cut the three steps from the low side, then reverse the opposite cap.
    stairs = ((0, 1, 6), (1, 2, 4), (2, 3, 4), (1, 4, 6), (4, 5, 6), (0, 6, 7))
    for (obj, face, surface, slot, material), (corners, normal) in editable_room().items():
        triangles = ((0, 1, 2), (0, 2, 3))
        if face == "12":
            triangles = stairs
        elif face == "13":
            triangles = tuple((7 - c, 7 - b, 7 - a) for a, b, c in stairs)
        unit = [value / math.hypot(*normal) for value in normal]
        for indices in triangles:
            yield {"object": obj, "face": face, "surface": surface, "slot": slot,
                   "material": material, "corners": [
                       {"position": list(corners[i][0]), "normal": list(unit),
                        "uv0": list(corners[i][1]), "uv1": [0, 0]} for i in indices
                   ]}


def fixture_snapshot(scenario, revision, hashes, edited):
    editable = scenario == "editable-blockout"
    geometry = list(fixture_room()) if editable else []
    pixels = []
    for index, surface in enumerate(sorted(SURFACES)):
        offset = 0.5 if scenario == "wall-drag" and edited and surface == "wall" else 0
        material = surface + "-paint"
        if scenario == "ceiling-only" and edited and surface == "ceiling":
            material = "office-ceiling"
        count = 2 if scenario == "changed-topology" and edited and surface == "wall" else 1
        for face in range(0 if editable else count):
            corners = [
                {"position": [x + offset, y, index + face], "normal": [0, 0, 1],
                 "uv0": [x, y], "uv1": [x / 2, y / 2]}
                for x, y in ((0, 0), (1, 0), (0, 1))
            ]
            geometry.append({"object": surface, "face": f"{surface}-{face}", "surface": surface,
                             "slot": index, "material": material, "corners": corners})
        value = 120 + index
        if edited and (scenario == "moved-light" or material == "office-ceiling"
                       or (editable and surface == "ceiling")):
            value += 20
        pixels.append({"surface": surface, "xy": [index + 1, index + 2],
                       "rgba": [value, 110, 100, 200], "flat": [100, 100, 100, 200]})
    light = "moved" if scenario == "moved-light" and edited else "room"
    return {"revision": revision, "frame_revision": revision, "geometry_revision": revision,
            "source_hashes": dict(hashes), "geometry": geometry,
            "view": {"camera": "room", "exposure": 0, "color_transform": "sRGB", "lighting": light},
            "pixels": pixels}


def fixture():
    """Generate independent mutable records for tests, with clearly synthetic receipts."""
    hashes = {"tiles": hashlib.sha256(b"synthetic tiles").hexdigest()}
    rows = []

    def add_row(mode, scenario, engine, renderer, session):
        index = len(rows)
        undo = scenario == "late-bake-after-undo"
        phases = {}
        for phase in PHASES:
            edited = phase != "baseline"
            revision = (3 if undo else 2) if edited else 1
            reference = fixture_snapshot(scenario, revision, hashes, edited)
            phases[phase] = {"reference": reference, "observed": deepcopy(reference)}
        rows.append({"engine": engine, "renderer": renderer, "scenario": scenario, "mode": mode,
                     "session": session, "receiver_session": f"receiver-{index}",
                     "receiver_version": "synthetic", "build": "a" * 64, "phases": phases,
                     "reference_evidence": f"synthetic-reference-{index}",
                     "observed_evidence": f"synthetic-observed-{index}",
                     "late_bake": {"revision": 2, "arrived_after_undo": True} if undo else None})

    for scenario in ACTIONS + GEOMETRY:
        for engine, renderers in RENDERERS.items():
            for renderer in renderers:
                add_row("independent", scenario, engine, renderer, f"independent-{len(rows)}")
        for cohort in range(max(map(len, RENDERERS.values()))):
            for engine, renderers in RENDERERS.items():
                renderer = renderers[cohort % len(renderers)]
                add_row("simultaneous", scenario, engine, renderer, f"all-{scenario}-{cohort}")
    return {"version": 1, "kind": "synthetic", "fixture": "patterned-room",
            "candidate": "0" * 40, "source_hashes": hashes, "rows": rows}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("capture", type=Path, nargs="?")
    mode.add_argument("--fixture", action="store_true", help="write synthetic checker data to stdout")
    parser.add_argument("--candidate", help="require native evidence for this full Git SHA")
    args = parser.parse_args()
    if args.candidate is not None and (args.fixture or not digest(args.candidate, 40)):
        parser.error("--candidate requires a capture and a full lowercase Git SHA")
    if args.fixture:
        print(json.dumps(fixture(), separators=(",", ":")))
        return 0
    try:
        capture = json.loads(args.capture.read_text(encoding="utf-8-sig"),
                             object_pairs_hook=unique_fields, parse_float=json_float,
                             parse_constant=json_float)
        check(capture)
        if args.candidate is not None:
            require(capture["kind"] == "native" and capture["candidate"] == args.candidate,
                    "capture: expected native evidence for the requested candidate")
    except (ValueError, OSError, OverflowError, RecursionError) as exc:
        print(exc, file=sys.stderr)
        return 1
    print(f"{capture['kind']} capture passed {len(capture['rows'])} receiver rows for "
          f"{capture['candidate']}. Verify native capture provenance separately.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
