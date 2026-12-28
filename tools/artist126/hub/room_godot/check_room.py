# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline checks for witnessed Godot room observations."""

from collections import Counter
import math
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "room"))
import a126_room_fixture as fixture


def require(ok, why):
    if not ok:
        raise ValueError(why)


def image(manifest, path):
    if not path:
        return {}
    src = manifest["images"][path]
    rgba = bytes(v for row in src["pixels_rgb"] for rgb in row for v in (*rgb, 255))
    return dict(width=src["width"], height=src["height"], rgba=rgba.hex())


def vectors(points, size):
    require(all(len(p) == size and all(type(x) in (float, int) and math.isfinite(x)
                                       for x in p) for p in points), "invalid coordinates")


def channel(record, count, optional=False):
    points, decoded, matches = record
    require(matches is True and len(points) == decoded and
            (decoded == count or (optional and decoded == 0)), "missing or divergent UV channel")
    vectors(points, 2)
    if points:
        require(len(set(map(tuple, points))) >= 3, "collapsed UVs")
    return points


def material(surface, expected, manifest, missing):
    require(surface["name"] == expected["name"], "wrong active material")
    for field, role in (("base", "Base_Map"), ("normal", "Normal_Map"), ("rough", "Roughness_Map")):
        path = expected["maps"].get(role)
        if missing and expected["name"] == "Office Ceiling":
            path = None
        require(surface[field] == image(manifest, path), f"{surface['name']} wrong {field} pixels")


def area(points):
    a, b, c = points
    u = [x-y for x, y in zip(b, a)]
    v = [x-y for x, y in zip(c, a)]
    return math.hypot(*(u[i]*v[j]-u[j]*v[i] for i in range(len(u)) for j in range(i)))


def edges(points):
    return list(zip(points, points[1:] + points[:1]))


def coverage(polygon, pieces):
    # Export mirrors X and reverses the polygon. Godot reverses each triangle again.
    boundary = Counter(edges(polygon))
    actual = Counter(edge for piece in pieces for edge in edges(piece))
    interior = actual - boundary
    require(boundary <= actual and all(n == 1 and interior[b, a] == 1
                                       for (a, b), n in interior.items()), "wrong winding or boundary")
    normal = [sum(axis) for axis in zip(*(fixture.cross(a, b) for a, b in boundary))]
    require(math.isclose(math.hypot(*normal), sum(area(piece) for piece in pieces)),
            "overlapping or missing geometry")


def triangles(source, slot, xyz, indices, uv, uv2):
    faces = {}
    for face, number in zip(source.faces, source.slots):
        if number == slot:
            points = [source.vertices[i] for i in face]
            faces[tuple((-x, y, z) for x, y, z in points)] = []
    require(len(indices) == sum(len(f)-2 for f in faces)*3 and all(type(i) is int and 0 <= i < len(xyz)
                                                         for i in indices), "invalid triangle indices")
    seen = set()
    for start in range(0, len(indices), 3):
        ids = indices[start:start+3]
        points = [tuple(xyz[i]) for i in ids]
        require(area(points) > 1e-8, "collapsed geometry")
        for channel_points in (uv, uv2):
            if channel_points:
                require(area([channel_points[i] for i in ids]) > 1e-8, "flat UV triangle")
        tri = frozenset(points)
        face = next((f for f in faces if tri <= set(f)), None)
        require(tri not in seen and face and len(faces[face]) < len(face)-2, "duplicate or misplaced triangle")
        seen.add(tri)
        faces[face].append(points)
    for polygon, pieces in faces.items():
        coverage(polygon, pieces)


def geometry(manifest, key, surfaces, stage, strict):
    mesh = manifest["meshes"][{"10": "0", "20": "1", "30": "2"}[key]]
    source = fixture.ramp_mesh() if key == "30" else fixture.room_mesh("room")
    slots = set(source.slots)
    if key == "10" and stage == 2:
        slots.remove(4)
    require(len(surfaces) == len(slots) and {s["slot"] for s in surfaces} == slots,
            "unexpected or duplicate material slots")
    for surface in surfaces:
        slot = surface["slot"]
        expected = manifest["materials"][str(mesh["material_ids"][slot])]
        material(surface, expected, manifest, stage == 0)
        xyz, indices = surface["positions"], surface["indices"]
        vectors(xyz, 3)
        uv = channel(surface["uv"], len(xyz))
        uv2 = channel(surface["uv2"], len(xyz), optional=not strict)
        triangles(source, slot, xyz, indices, uv, uv2)
        if key != "30" and slot == 2:
            require(all(abs(u-x) < .001 and abs(v-(1-z)) < .001 for (x, _, z), (u, v) in zip(xyz, uv)),
                    "wrong ceiling UV projection")


def owned_nodes(report, stage):
    rows = report["nodes"]
    nodes = {n["instance"]: n for n in rows}
    require(len(nodes) == len(rows) and all(n["owned"] is True for n in rows), "duplicate or unowned node")
    root = report["root"]
    require([i for i in nodes if nodes[i]["parent"] == report["scene"]] == [root], "wrong editor root")
    linked = [n for n in rows if n["id"]]
    links = {str(n["id"]): n["instance"] for n in linked}
    require(len(links) == len(linked) and links == report["links"] and
            {"10", "11", "20", "30"} <= links.keys() and ("12" in links) == (stage < 2),
            "missing, stale or duplicate owner")
    parents = {"10": None, "11": "10", "20": None, "21": "20", "22": "21",
               "23": "21", "30": None, "40": None, "41": None}
    if stage < 2:
        parents["12"] = "10"
    require(links.keys() == parents.keys() and all(nodes[links[k]]["parent"] == links.get(v, root)
                                                 for k, v in parents.items()), "wrong fixture hierarchy")
    require(all(nodes[links[k]]["kind"] == "MeshInstance3D" for k in ("10", "20", "30")), "wrong mesh node")
    return nodes


def inventory(report, stage):
    nodes = owned_nodes(report, stage)
    family = set(report["family"])
    if stage < 2:
        require(report["links"]["12"] in family, "untracked stairs")
        for n in report["nodes"]:
            if n["parent"] in family:
                require(n["instance"] in family, "untracked helper")
    else:
        require(not report["remaining"] and family.isdisjoint(nodes), "surviving stair family")
    return nodes


def check(manifest, receipt, reports, strict=False):
    first, live, final = reports
    requests = receipt["connections"]
    require(len(requests) == 2 and requests[0]["sender"] != requests[1]["sender"]
            and receipt["pid"] > 0 and receipt["run"], "wrong process sequence")
    inventories = []
    for stage, report in enumerate(reports):
        request = requests[min(stage, 1)]
        require(report["stage"] == stage and report["editor"] is True and report["pid"] == receipt["pid"]
                and report["request"] == request and request["run"] == receipt["run"]
                and request["sender"] > 0 and request["sender"] != receipt["pid"]
                and 0 < report["port"] == request["port"] <= 65535, "stale editor observation")
        binding = report["binding"]
        require(binding["session"] and binding["peer"] and binding["scene"] == first["binding"]["scene"]
                and report["scene"] == first["scene"] and report["title"] == first["title"]
                and report["title"] in ("Artist 1.2.6 Room", "room"), "wrong scene")
        counts = report["counts"]
        require(report["commits"] == counts["sync"] == counts["sync_end"] == 1 and counts.get("delete", 0) == int(stage == 2)
                and counts["mesh"] >= 3, "unexpected sync, mesh or deletion count")
        inventories.append(inventory(report, stage))
        require(set(report["meshes"]) == {"10", "20", "30"}, "wrong mesh owners")
        for key, surfaces in report["meshes"].items():
            geometry(manifest, key, surfaces, stage, strict)
    require(first["binding"]["session"] != live["binding"]["session"] and live["binding"] == final["binding"]
            and live["root"] == final["root"] != first["root"], "wrong reconnect or resync")
    require(first["links"].keys() == live["links"].keys(), "owner drift on reconnect")
    family = set(live["family"])
    require(set(first["family"]) <= family == set(final["family"]), "lost stair tracking")
    require({i: n for i, n in inventories[1].items() if i not in family} == inventories[2],
            "unrelated change or stale helper")
    for key, surfaces in live["meshes"].items():
        before = first["meshes"][key]
        require([{**s, "base": {}} for s in before] == [{**s, "base": {}} for s in surfaces],
                "geometry or slots changed on reconnect")
        survivors = [s for s in surfaces if key != "10" or s["slot"] != 4]
        require(survivors == final["meshes"][key], "surviving surfaces changed")


def hierarchy(report):
    # walk() emits parents first. Replace process-local IDs with preorder indices.
    indices = {report["scene"]: -1}
    rows = []
    for index, node in enumerate(report["nodes"]):
        require(node["parent"] in indices and node["instance"] not in indices, "invalid node tree")
        rows.append((indices[node["parent"]], node["id"], node["name"], node["kind"], node["pair"]))
        indices[node["instance"]] = index
    return rows


def check_reopen(receipt, final, pid, offline):
    previous = {receipt["pid"], *(conn["sender"] for conn in receipt["connections"])}
    require(type(pid) is int and pid > 0 and pid not in previous and offline.get("pid") == pid
            and offline["run"] == receipt["run"] and offline["editor"] is True
            and offline["offline"] is True, "wrong offline editor")
    # No tracked live instance IDs can be tested in the fresh editor.
    owned_nodes(offline, 2)
    require(offline["title"] == final["title"] and hierarchy(offline) == hierarchy(final),
            "saved hierarchy or owner changed")
    require(offline["meshes"].keys() == final["meshes"].keys(), "saved mesh owners changed")
    for key, surfaces in final["meshes"].items():
        expected = [dict(s, uv=s["uv"][0], uv2=s["uv2"][0]) for s in surfaces]
        require(offline["meshes"][key] == expected, f"saved surfaces changed for owner {key}")
