# SPDX-License-Identifier: GPL-2.0-or-later
"""Hub-only paired Unity room trial. Requires ROOM126_SLOT_END and the paired sender overlay."""

import argparse
from collections import Counter
import math
import os
from pathlib import Path
import secrets
import shutil
import subprocess
import sys
import time

HERE = Path(__file__).resolve().parent
HUB = HERE.parent / "artist126/hub"
sys.path[:0] = [str(HUB / "room"), str(HUB / "paired/sender")]
import pairbase
import smoke
from smoke import digest, hashes, publish, read, require

PROBE = HERE / "connected_room127/ConnectedRoom.cs"
TARGETS = ("desktop", "standalone_vr")


def near(actual, expected):
    return len(actual) == len(expected) and all(abs(a-b) < 1e-5 for a, b in zip(actual, expected))


def twice_area(a, b, c):
    return (b[0]-a[0])*(c[1]-a[1]) - (b[1]-a[1])*(c[0]-a[0])


def surfaces(mesh):
    # export.cpp and GlbReader.ReadPrimitive each mirror X and invert V.
    # Unity local positions and UV0 therefore match the original C5 corners.
    uvs = iter(mesh.uvs())
    for face in mesh.faces:
        corners = [(*mesh.vertices[i], *next(uvs)) for i in face]
        area = sum(twice_area(corners[0][-2:], b[-2:], c[-2:])
                   for b, c in zip(corners[1:], corners[2:]))
        yield corners, abs(area)


def mapped(row, faces, stretch):
    n = row["vertices"]
    uv, xyz, indices = row.get("uv"), row.get("points"), row.get("triangles")
    if type(n) is not int or n < 3 or not uv or not xyz or not indices:
        return False
    if len(uv) != 2*n or len(xyz) != 3*n or len(indices) % 3:
        return False
    if any(type(i) is not int or not 0 <= i < n for i in indices):
        return False
    if not all(math.isfinite(v) for v in uv + xyz):
        return False
    # Preserve UV seams even when the receiver splits vertices or reorders faces.
    corners = [(xyz[3*i]/stretch, *xyz[3*i+1:3*i+3], *uv[2*i:2*i+2]) for i in range(n)]
    matches = [{f: j for f, (face, _) in enumerate(faces)
                for j, expected in enumerate(face) if near(point, expected)} for point in corners]
    edges = [Counter() for _ in faces]
    areas = [0.0] * len(faces)
    for start in range(0, len(indices), 3):
        a, b, c = indices[start:start+3]
        shared = matches[a].keys() & matches[b].keys() & matches[c].keys()
        if len(shared) != 1:
            return False
        face = shared.pop()
        area = abs(twice_area(*(corners[i][-2:] for i in (a, b, c))))
        if area <= 1e-8:
            return False
        areas[face] += area
        x, y, z = (matches[i][face] for i in (a, b, c))
        edges[face].update(tuple(sorted(edge)) for edge in ((x, y), (y, z), (z, x)))
    # Each original edge occurs once and every triangulation diagonal twice.
    for i, (face, area) in enumerate(faces):
        if not math.isclose(areas[i], area, rel_tol=1e-5, abs_tol=1e-6):
            return False
        for j in range(len(face)):
            if edges[i].pop(tuple(sorted((j, (j+1) % len(face)))), 0) != 1:
                return False
        if any(count != 2 for count in edges[i].values()):
            return False
    return True


def validate(room, reports, token, pid):
    import room127
    sources = [list(surfaces(m)) for m in room127.geometry()]
    expected = {o["id"]: o for o in room["objects"]}
    require(len(reports) == 2 and len(expected) == 10, "incomplete room")
    for index, report in enumerate(reports):
        require((report["run"], report["pid"], report["stage"]) == (token, pid, index),
                "wrong trial or stage")
        require(report["opened"] == 2, "both shared walls must have a doorway")
        rows = {r["id"]: r for r in report["items"]}
        require(rows.keys() == expected.keys() and len(report["items"]) == len(rows), "placement inventory")
        meshes, geometry, bindings = {}, {}, {}
        for key, obj in expected.items():
            row = rows[key]
            require(row["name"] == obj["name"] and near(row["position"], obj["position"])
                    and near(row["scale"], obj["scale"]) and
                    (near(row["rotation"], obj["rotation"]) or
                     near(row["rotation"], [-v for v in obj["rotation"]])), f"placement {key}")
            require(row["guid"] and row["mesh"] and row["instance"], f"missing asset {key}")
            asset = row["guid"], row["mesh"]
            require(meshes.setdefault(obj["mesh"], asset) == asset, f"split source {key}")
            material = Path(room["materials"][obj["material"]]["path"]).stem
            require(row["material"] == material and row["binding"], f"material {key}")
            require(bindings.setdefault(row["binding"], material) == material, f"material alias {key}")
            data = tuple(row.get(k) for k in ("points", "triangles", "uv", "vertices", "width"))
            require(geometry.setdefault(asset, data) == data, f"conflicting shared mesh {key}")
            stretch = 4/3 if index and obj["mesh"] == 0 else 1
            require(mapped(row, sources[obj["mesh"]], stretch), f"UV {key}")
            # C5 walls use Fit to Mesh. Only the fitted X extent follows the wall edit.
            box = [3 + index, 3, 0.2] if obj["mesh"] == 0 else obj["collider"] or []
            require(isinstance(row.get("box"), list) and near(row["box"], box), f"collider {key}")
            if obj["mesh"] == 0:
                require(near([row["width"]], [3 + index]), f"source edit {key}")
            if index:
                baseline = first[key]
                if obj["mesh"] == 0:
                    baseline = dict(baseline, points=row["points"], width=row["width"],
                                    box=[row["box"][0], *baseline["box"][1:]])
                require(row == baseline, f"changed binding {key}")
        require(len({r["instance"] for r in rows.values()}) == len(rows), "duplicate placement")
        require(len({g for g, m in meshes.values()}) == len({m for g, m in meshes.values()}) == 4,
                "unrelated sources aliased")
        placements = {r["instance"] for r in rows.values()}
        assets = {m for _, m in meshes.values()}
        require(placements.isdisjoint(assets) and placements.isdisjoint(bindings)
                and assets.isdisjoint(bindings), "Unity object identity alias")
        if not index:
            first = rows


def pin_package(package):
    # Record what Unity will load, before adding the separately tracked probe.
    bridge = hashes(package)
    require(bridge == hashes(smoke.BRIDGE), "bridge drift")
    name = "Editor/" + PROBE.name
    require(name not in bridge and name + ".meta" not in bridge, "probe collision")
    probe = digest(PROBE)
    shutil.copyfile(PROBE, package / name)
    require(digest(package / name) == probe, "probe drift")
    return dict(bridge=bridge, probe=probe)


def publish_receipt(root, pins, **evidence):
    staged = hashes(root / "host/unity/Packages" / smoke.BRIDGE.name)
    name = "Editor/" + PROBE.name
    require(staged.pop(name, None) == pins["probe"], "staged probe changed")
    # Unity creates this sidecar on first import. All original .meta files remain pinned.
    staged.pop(name + ".meta", None)
    require(staged == pins["bridge"], "staged bridge changed")
    publish(root / "receipt.json", dict(**evidence, **pins))


def prepare(root, *, pins=None):
    import room127
    require(root.is_absolute() and root.resolve() == root and " " not in str(root), "absolute scratch path without spaces")
    for parent in root.parents:
        for marker in (".git", "Assets", "ProjectSettings", "*.scene", "Blendity.project", "Blendity.settings",
                       "*.blend", "*.uproject", "project.godot"):
            require(not next(parent.glob(marker), None), f"outside projects only ({parent})")
    root.mkdir()
    room = room127.prepare(root / "source")
    shutil.copytree(root / "source", root / "project")
    # Reuse the proven Unity package and module layout, with only our entry point active.
    smoke.prepare(root / "host")
    package = root / "host/unity/Packages" / smoke.BRIDGE.name
    staged = pin_package(package)
    if pins is not None:
        pins.update(staged)
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith(("BLENDITY_", "ROOM126_DIR", "ROOM127_"))}
    for name in ("prefs", "trash", "cache"):
        (root / name).mkdir()
        env["BLENDITY_" + name.upper() + ("" if name == "trash" else "_DIR")] = str(root / name)
    env.update(BLENDITY_PROJECT=str(root / "project"), BLENDITY_LIVELINK_AUTOSTART="0")
    return room, env


def send(root, sender, env, stage, token, frames):
    project = root / "project"
    for name in ("room.scene", "Blendity.settings"):
        shutil.copyfile(root / TARGETS[stage] / name, project / name)
    inputs = {p: digest(p) for p in (project / "room.scene", project / "Blendity.settings")}
    args = [sender, "--headless-screenshot", root / f"sender{stage}.png", "--size", "420x300",
            "--frames", str(frames)]
    for cmd in ("open " + (project / "room.scene").as_posix(), "blockout wait",
                "livelink identity enable", "livelink start 0", "livelink pair enable"):
        args += ["--cmd", cmd]
    log = root / "sender.log"
    with log.open("xb") as output, smoke.child(args, cwd=project, env=env, stdout=output,
                                               stderr=subprocess.STDOUT) as process:
        end = time.monotonic() + min(120, pairbase._remaining())
        while process.poll() is None and time.monotonic() < end:
            scope = pairbase._scope(root)
            if scope:
                break
            time.sleep(.1)
        else:
            raise RuntimeError(f"missing paired sender, inspect {log}")
        port = pairbase._port(root, process)
        publish(root / f"connect{stage}.json", dict(run=token, port=port, stage=stage, **scope))
        smoke.wait(root / f"capture{stage}.json", process, min(120, pairbase._remaining()))
        require(process.wait(timeout=min(240, pairbase._remaining())) == 0, "sender exit")
    require(pairbase._scope(root) == scope and all(digest(p) == h for p, h in inputs.items()),
            "sender scope or input changed")
    log.rename(root / f"sender{stage}.log")


def run(root, tests, sender, unity, frames):
    import room127
    pairbase._remaining()
    require(1 <= frames <= 1000000, "invalid frame budget")
    pins = {}
    room, env = prepare(root, pins=pins)
    with (root / "fixture.log").open("xb") as log:
        subprocess.run([tests, "--group", "p127_connected_room127"], cwd=root, check=True, stdout=log,
                       stderr=subprocess.STDOUT, timeout=min(120, pairbase._remaining()),
                       env=dict(env, BLENDITY_CONNECTED_ROOM127="1", BLENDITY_TEST_FILTER="Connected room"))
    for name in ("room.scene", "Blendity.settings"):
        require(digest(root / TARGETS[0] / name) != digest(root / TARGETS[1] / name), f"unchanged {name}")
    token = secrets.token_hex(16)
    args = [unity, "-batchmode", "-projectPath", root / "host/unity", "-executeMethod",
            "Blendity.LiveLink.ConnectedRoom.Run", "-logFile", root / "unity.log"]
    with smoke.child(args, cwd=root, env=dict(env, ROOM127_ROOT=str(root), ROOM127_RUN=token),
                     abort=root / "abort") as process:
        smoke.wait(root / "ready", process, min(240, pairbase._remaining()))
        for stage in range(2):
            send(root, sender, env, stage, token, frames)
        require(process.wait(timeout=min(60, pairbase._remaining())) == 0, "Unity exit")
    room127.verify(root / "source")
    reports = [read(root / f"capture{i}.json") for i in range(2)]
    validate(room, reports, token, process.pid)
    publish_receipt(root, pins, run=token, pid=process.pid,
                    binaries=[digest(path) for path in (tests, sender, unity)],
                    inputs={target: hashes(root / target) for target in TARGETS},
                    captures=[digest(root / f"capture{i}.json") for i in range(2)])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    for binary in ("tests", "sender", "unity"):
        parser.add_argument(binary, type=lambda name: Path(name).resolve(strict=True))
    parser.add_argument("--frames", type=int, default=90000)
    args = parser.parse_args()
    run(args.directory, args.tests, args.sender, args.unity, args.frames)
