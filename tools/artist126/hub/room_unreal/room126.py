# SPDX-License-Identifier: GPL-2.0-or-later
"""Stage, run or recheck an isolated Unreal 5.8 Office Ceiling trial."""
import argparse
from collections import Counter, defaultdict
import hashlib
from itertools import combinations
import math
import os
from pathlib import Path
import re
import secrets
import shutil
import subprocess
import sys

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[3]
sys.path.insert(0, str(HERE.parent / "room"))
import smoke
from evidence import require


def replace(path, anchor, text):
    original = path.read_text(encoding="utf8")
    require(original.count(anchor) == 1, f"changed probe anchor in {path}")
    path.write_text(original.replace(anchor, text), encoding="utf8")


def stage(root):
    from importlib import import_module
    for parent in root.resolve().parents:
        require(not (parent / ".git").exists() and not (parent / "Assets").exists()
                and not (parent / "project.godot").exists() and not any(parent.glob("*.uproject")),
                f"choose scratch outside projects and checkouts ({parent})")
    root.mkdir()
    smoke.fixture("prepare", root / "source")
    smoke.fixture("verify", root / "source")
    sys.path.insert(0, str(REPO / "tools/ll125/volumes"))
    import_module("sandbox").project(root / "Live")
    module = root / "Live/Plugins/BlendityLiveLink/Source/BlendityLiveLink"
    private = module / "Private"
    # Replace the copied volume probe, leaving only the room observer.
    (private / "HubObserve.cpp").unlink()
    shutil.copyfile(HERE / "Room126.inl", private / "Room126.inl")
    close = "} // namespace BlendityLighting"
    observer = (HERE / "RoomEnvironment.inl").read_text(encoding="utf8")
    replace(private / "LinkLighting.cpp", close, observer + "\n" + close)
    replace(module / "BlendityLiveLink.Build.cs", '"Renderer",', '"Json", "Renderer",')
    replace(private / "BlendityLinkApplier.h", "friend struct FBlendityBulk;",
            "friend struct FBlendityBulk;\n\tfriend struct FRoom126;\n\tint32 RoomSync = 0, RoomDeletes = 0;")
    replace(private / "BlendityLinkApplier.cpp", "// A scoped revision",
            'if (M.type == "sync") ++RoomSync;\n\tif (M.type == "delete") ++RoomDeletes;\n\t// A scoped revision')
    replace(private / "BlendityLinkClient.h", "int32 Messages = 0;", "int32 RoomConnections = 0, Messages = 0;")
    replace(private / "BlendityLinkClient.cpp", "Messages = 0;", "++RoomConnections;\n\t\tMessages = 0;")
    plugin = private / "BlendityLiveLinkModule.cpp"
    replace(plugin, '#include "BlendityLinkSnapshot.h"', '#include "BlendityLinkSnapshot.h"\n#include "Room126.inl"')
    replace(plugin, "Client.Tick();",
            "static FRoom126 Probe;\n\t\tClient.bAutoConnect = false;\n\t\tif (!Probe.Offline) Client.Tick();\n\t\tProbe.Tick(Client);")
    smoke.publish(root / "stage.json", dict(files=smoke.hashes(root), run=secrets.token_hex(16)))


def reference(source):
    """Group source face corners by native slot in Unreal cm and glTF UV space."""
    manifest = smoke.read(source / "room.json")
    require(manifest["version"] == 1, "wrong source")
    scene = (source / "room.scene").read_text(encoding="utf8")
    objects = {int(k): (int(parent), name) for k, parent, name in
               re.findall(r'^object (\d+) (\d+) "([^"]+)"', scene, re.M)}
    colors = {k: tuple(map(float, rgb.split())) for k, rgb in
              re.findall(r'^material (\d+) [^\n]*\n(?:(?!material ).*\n)*?Base_Color (.*)$', scene, re.M)}
    meshes = {}
    for owner, block in zip((10, 20, 30), re.split(r"^mesh ", scene, flags=re.M)[1:], strict=True):
        mesh = manifest["meshes"][block.split()[0]]
        vertices, faces, uv = [], [], []
        for line in block.splitlines():
            fields = line.split()
            if fields[:1] == ["v"]:
                vertices.append(tuple(map(float, fields[1:])))
            if fields[:1] == ["f"]:
                faces.append(list(map(int, fields[2:])))
            if fields[:1] == ["t"]:
                uv.append(tuple(map(float, fields[1:])))
        groups = defaultdict(list)
        coords = iter(uv)
        for slot, face in zip(mesh["face_slots"], faces, strict=True):
            polygon = []
            for index in face:
                x, y, z = vertices[index]
                u, v = next(coords)
                polygon.append((100*z, 100*x, 100*y, u, 1-v))
            groups[slot].append(polygon)
        require(next(coords, None) is None, "extra UVs")
        meshes[owner] = {}
        for slot, polygons in groups.items():
            key = str(mesh["material_ids"][slot])
            meshes[owner][slot] = manifest["materials"][key]["name"], polygons, colors[key]
    return objects, meshes, manifest["images"]


def pixels(image):
    return f"{image['width']}x{image['height']}:" + "".join(
        bytes([*rgb, 255]).hex().upper() for row in image["pixels_rgb"] for rgb in row)


def geometry(item, expected, images, stage):
    require(item["channels"] == 1 and item["asset"], "wrong UV count or missing asset")
    parts = item["sections"]
    require(len(parts) == len(expected) and {p["slot"] for p in parts} == expected.keys(), "wrong sections")
    for part in parts:
        name, faces, color = expected[part["slot"]]
        require(part["name"] == name, "wrong material")
        require(len(part["color"]) == 3 and all(math.isclose(v, c, abs_tol=.0001)
                for v, c in zip(part["color"], color)), "wrong material color")
        role = "wall" if name.startswith("Room Walls") else "ceiling" if name == "Office Ceiling" and stage else None
        wanted = pixels(images[f"Assets/room/{role}/albedo.png"]) if role else "white"
        require(part["pixels"] == wanted, f"{name} base map mismatch")
        if role == "wall":
            normal = images["Assets/room/wall/normal.png"]
            rough = images["Assets/room/wall/roughness.png"]
            packed = dict(rough, pixels_rgb=[[[255, rgb[0], 255] for rgb in row] for row in rough["pixels_rgb"]])
            require(part["normal"] == pixels(normal) and part["orm"] == pixels(packed), "wall data maps")
        corners = part["corners"]
        require(len(corners) == sum(3*(len(face)-2) for face in faces), f"{name} triangle count")
        # Match positions and UVs together, independent of native index order and diagonal choice.
        seen = [set() for face in faces]
        for offset in range(0, len(corners), 3):
            triangle = corners[offset:offset+3]
            matches = []
            for i, face in enumerate(faces):
                indices = [j for c in triangle for j, ref in enumerate(face)
                           if len(c) == 5 and all(math.isclose(a, b, abs_tol=.001) for a, b in zip(c, ref))]
                if len(indices) == len(set(indices)) == 3:
                    matches.append((i, tuple(indices)))
            require(len(matches) == 1, f"{name} wrong geometry or UV")
            i, key = matches[0]
            seen[i].add(key)
        for face, triangles in zip(faces, seen):
            require(len(triangles) == len(face)-2 and len(set().union(*triangles)) == len(face),
                    f"{name} incomplete face")
            edges = Counter(tuple(sorted(edge)) for t in triangles for edge in combinations(t, 2))
            for i in range(len(face)):
                require(edges.pop(tuple(sorted((i, (i+1) % len(face)))), 0) == 1, f"{name} boundary")
            require(all(count == 2 for count in edges.values()), f"{name} interior edge")
            # All fixture faces have planar UVs. Reject folds across concave stair outlines.
            def area(loop):
                return sum(face[a][3]*face[b][4] - face[b][3]*face[a][4]
                           for a, b in zip(loop, loop[1:] + loop[:1]))
            polygon = area(list(range(len(face))))
            require(all(area(t)*polygon < 0 for t in triangles) and
                    math.isclose(sum(area(t) for t in triangles), -polygon), f"{name} winding or overlap")


def check_environment(reports, actors):
    identities = []
    for report in reports:
        guid = report.get("environment")
        require(isinstance(guid, str) and re.fullmatch("[0-9a-fA-F]{32}", guid) and int(guid, 16),
                "missing environment identity")
        identities.append(int(guid, 16))
    first, restored, final = identities
    require(first != restored and restored == final, "environment lifecycle")
    require(set(identities).isdisjoint(int(actor, 16) for actor in actors), "environment aliases owner")


def check(source, receipt, reports):
    labels, meshes, images = reference(source)
    requests = receipt["connections"]
    require(len(requests) == 2 and len({r["sender"] for r in requests}) == 2 and len(reports) == 3,
            "incomplete sequence")
    actors = {}
    for stage, report in enumerate(reports):
        request = requests[min(stage, 1)]
        require(request["run"] == receipt["run"] and 0 < request["port"] <= 65535 and
                request["sender"] > 0 and request["sender"] != receipt["pid"] and
                report["pid"] == receipt["pid"] > 0 and report["stage"] == stage and
                report["request"] == request, "stale session")
        require(report["sync"] == 1 and report["deletes"] == int(stage == 2) and
                report["messages"] > (reports[1]["messages"] if stage == 2 else 0), "wrong sync or deletion")
        require(report["extras"] == [], "unexpected world actors")
        items = {x["id"]: x for x in report["items"]}
        if stage == 2:
            del labels[12]
            del meshes[10][4]
        require(len(items) == len(report["items"]) and items.keys() == labels.keys(), "wrong owners")
        for owner, item in items.items():
            actor = item["actor"]
            require((item["parent"], item["label"]) == labels[owner] and re.fullmatch("[0-9A-Fa-f]{32}", actor) and
                    int(actor, 16) and actors.setdefault(owner, actor) == actor, "lost or replaced actor")
        require(len(set(actors.values())) == len(actors), "duplicate actor")
        for owner in meshes:
            geometry(items[owner], meshes[owner], images, stage)
        require(len({items[k]["asset"] for k in meshes}) == 3, "shared mesh asset")
    check_environment(reports, actors.values())


MAP = "/Game/Room1312"
LEVEL = "Live/Content/Room1312.umap"
ASSETS = "Live/Content/Blendity"


def asset_file(path):
    match = re.fullmatch(r"/Game/Blendity/((?:[A-Za-z0-9_]+/)*([A-Za-z0-9_]+))\.\2", path)
    require(match, f"invalid durable asset {path}")
    return f"{ASSETS}/{match[1]}.uasset"


def check_offline(source, receipt, final, proof, report, baked):
    pid = proof["pid"]
    require(proof["run"] == receipt["run"] == report["run"] and
            report["pid"] == pid > 0 and pid != receipt["pid"] and
            all(pid != r["sender"] for r in receipt["connections"]) and
            report["map"] == MAP and report["connections"] == report["messages"] == 0,
            "wrong offline session")
    require(baked["run"] == receipt["run"] and baked["pid"] == receipt["pid"] and
            baked["map"] == MAP and baked["connections"] == 2 and
            baked["messages"] == final["messages"], "wrong bake session")
    require(not (Counter(report["background"]) - Counter(baked["background"])), "unexpected offline helper")
    expected = durable(source, final, baked)
    require(durable(source, final, report) == expected, "changed durable binding or mesh")


def durable(source, final, report):
    require(report["extras"] == [], "unexpected actors or invalid components")
    paths = {}
    before = {row["id"]: row for row in final["items"]}
    after = {row["id"]: row for row in report["items"]}
    labels, meshes, images = reference(source)
    del labels[12]
    del meshes[10][4]
    require(len(after) == len(report["items"]) and after.keys() == before.keys() == labels.keys(),
            "lost or duplicate offline owner or retained staircase")
    cameras = {row["parent"]: row["actor"] for row in final["cameras"]}
    require(len(final["cameras"]) == len(report["cameras"]) == 2 and cameras.keys() == {40, 41} and
            cameras == {row["parent"]: row["actor"] for row in report["cameras"]} and
            all(re.fullmatch("[0-9A-Fa-f]{32}", guid) and int(guid, 16) for guid in cameras.values()) and
            len(set(cameras.values()) | {row["actor"] for row in after.values()}) == len(after) + 2,
            "missing, duplicate or changed camera helper")
    material_names, live_bindings = {}, {}
    for owner, item in after.items():
        live = before[owner]
        require(all(item[k] == live[k] for k in ("actor", "parent", "label")), "offline owner changed")
        if owner not in meshes:
            continue
        paths[owner] = asset_file(item["asset"])
        # Resolve the native binding against the sender-validated live section, never by tint alone.
        bindings = {part["slot"]: part for part in live["sections"]}
        sections = []
        for part in item["sections"]:
            original = bindings.get(part["slot"])
            require(original, "unexpected durable slot")
            name = original["name"]
            key = (owner, part["slot"])
            binding = part["binding"]
            paths[key] = asset_file(binding)
            require(material_names.setdefault(binding, name) == name and
                    live_bindings.setdefault(original["binding"], binding) == binding, "ambiguous material binding")
            for field, pixels_field in (("BaseMapAsset", "pixels"), ("NormalMapAsset", "normal"), ("ORMAsset", "orm")):
                if original.get(pixels_field, "white") != "white":
                    paths[key, field] = asset_file(part[field])
            sections.append(dict(part, name=name))
        geometry(dict(item, sections=sections), meshes[owner], images, 2)
    require(len({after[k]["asset"] for k in meshes}) == 3, "shared offline mesh")
    return paths


def bake_files(root):
    baked = smoke.read(root / "baked.json")
    paths = durable(root / "source", smoke.read(root / "2.json"), baked)
    files = {f"{ASSETS}/{name}": digest for name, digest in smoke.hashes(root / ASSETS).items()}
    for name in set(paths.values()):
        require(name in files and (root / name).stat().st_size, f"missing baked asset {name}")
    for name in (LEVEL, "receipt.json", "baked.json", "saved.txt"):
        files[name] = smoke.digest(root / name)
    return files


MARKER = "room.scene.ll125/identity"


def verify_copy(folder, stage_info, *, identity=False):
    """The fixture verifier checks known records. Also reject unexpected entries and links."""
    expected = {name.removeprefix("source/"): digest for name, digest in stage_info["files"].items()
                if name.startswith("source/")}
    require(MARKER not in expected, "unexpected staged scene identity")
    identity_digest = None
    if identity:
        expected[MARKER] = None
    directories = {parent.as_posix() for name in expected for parent in Path(name).parents}
    if identity:
        # Editor startup creates this empty directory (editor.cpp). No files are allowed in it.
        directories.add("Assets/Scenes")
    pending = [folder]
    while pending:
        directory = pending.pop()
        require(not directory.is_symlink() and directory.resolve() == directory.absolute(), "linked room directory")
        for path in directory.iterdir():
            name = path.relative_to(folder).as_posix()
            require(not path.is_symlink(), f"linked {name}")
            if path.is_dir():
                require(name in directories, f"unexpected directory {name}")
                pending.append(path)
                continue
            require(name in expected and path.is_file(), f"unexpected file {name}")
            digest = expected.pop(name)
            info = path.stat()
            require(info.st_nlink == 1, f"linked {name}")
            if name == MARKER:
                require(info.st_size == 32, "invalid scene identity size")
                token = path.read_bytes()
                require(re.fullmatch(rb"[0-9a-f]{32}", token), "invalid scene identity")
                identity_digest = hashlib.sha256(token).hexdigest()
            else:
                require(smoke.digest(path) == digest, f"changed {name}")
    require(not expected, f"missing room files {sorted(expected)}")
    return identity_digest


def verify(root, sender, editor, persist=False):
    receipt = smoke.read(root / "receipt.json")
    stage_info = smoke.read(root / "stage.json")
    require(receipt["run"] == stage_info["run"] and receipt["sender"] == smoke.digest(sender)
            and receipt["editor"] == smoke.digest(editor), "changed trial or binaries")
    for file, digest in {**stage_info["files"], **receipt["captures"]}.items():
        require(smoke.digest(root / file) == digest, f"changed {file}")
    if persist or "identity_sha256" in receipt:
        verify_copy(root / "source", stage_info)
        require(verify_copy(root / "sender", stage_info, identity=True) == receipt.get("identity_sha256"),
                "changed scene identity")
    smoke.fixture("verify", root / "source")
    smoke.fixture("verify", root / "sender")
    reports = [smoke.read(root / f"{i}.json") for i in range(3)]
    check(root / "source", receipt, reports)
    if persist:
        require((root / "saved.txt").read_text(encoding="utf8") == receipt["run"], "level save failed")
        proof = smoke.read(root / "offline-receipt.json")
        files = bake_files(root)
        files["offline.json"] = smoke.digest(root / "offline.json")
        require(files == proof["files"], "changed map, package or capture")
        check_offline(root / "source", receipt, reports[2], proof, smoke.read(root / "offline.json"),
                      smoke.read(root / "baked.json"))


def reopen(root, args, receipt):
    require(not (root / "offline.json").exists() and not (root / "offline-receipt.json").exists(),
            "stale offline evidence")
    level = root / LEVEL
    require(level.is_file() and level.stat().st_size > 0, "missing saved room")
    files = bake_files(root)
    # Use a separate preferences directory. The offline ticker bypasses discovery and the client.
    prefs = root / "offline-prefs"
    prefs.mkdir()
    command = [*args[:2], MAP, *args[3:], "-RoomOffline=" + receipt["run"], "-Log=RoomOffline.log"]
    with (root / "offline.log").open("xb") as log, smoke.child(
            command, cwd=root, stdout=log, stderr=subprocess.STDOUT,
            env=dict(os.environ, BLENDITY_PREFS_DIR=str(prefs))) as process:
        require(process.wait(timeout=300) == 0, "offline editor failed")
    files["offline.json"] = smoke.digest(root / "offline.json")
    smoke.publish(root / "offline-receipt.json", dict(run=receipt["run"], pid=process.pid, files=files))


def run(root, sender, editor, frames, persist=False):
    require(1 <= frames <= 1000000, "invalid frames")
    stage_info = smoke.read(root / "stage.json")
    for file, digest in stage_info["files"].items():
        require(smoke.digest(root / file) == digest, f"changed {file}")
    require({p.name for p in root.iterdir()} == {"stage.json", "source", "Live"}, "reuse or stale files")
    smoke.fixture("verify", root / "source")
    if persist:
        verify_copy(root / "source", stage_info)
    shutil.copytree(root / "source", root / "sender")
    for name in ("prefs", "trash", "cache"):
        (root / name).mkdir()
    receipt = dict(run=stage_info["run"], connections=[], sender=smoke.digest(sender), editor=smoke.digest(editor))
    args = [editor, root / "Live/Lobby.uproject", "/Engine/Maps/Entry", "-unattended", "-nosplash",
            "-NoSound", "-NoSourceControl", "-NoLiveCoding", "-NoAssetRegistryCache"]
    if persist:
        require(not (root / LEVEL).exists() and not (root / ASSETS).exists(), "stale room map or assets")
    with (root / "editor.log").open("wb") as log, smoke.child(
            args + (["-RoomSave"] if persist else []), cwd=root, stdout=log, stderr=subprocess.STDOUT,
            env=dict(os.environ, BLENDITY_PREFS_DIR=str(root / "prefs"))) as process:
        receipt["pid"] = process.pid
        smoke.wait(root / "ready", process, 300)
        ceiling = root / "sender" / smoke.CEILING
        if persist:
            verify_copy(root / "sender", stage_info)
        ceiling.rename(root / "withheld.png")
        smoke.send(root, sender, 0, receipt, frames, enable_identity=persist)
        require(not ceiling.exists(), "unexpected ceiling recovery")
        (root / "withheld.png").rename(ceiling)
        smoke.fixture("verify", root / "sender")
        if persist:
            receipt["identity_sha256"] = verify_copy(root / "sender", stage_info, identity=True)
        smoke.send(root, sender, 1, receipt, frames)
        if persist:
            require(verify_copy(root / "sender", stage_info, identity=True) == receipt["identity_sha256"],
                    "changed scene identity on reconnect")
        require(process.wait(timeout=90) == 0, "editor failed")
    receipt["captures"] = {f"{i}.json": smoke.digest(root / f"{i}.json") for i in range(3)}
    smoke.publish(root / "receipt.json", receipt)
    if persist:
        verify(root, sender, editor)
        require((root / "saved.txt").read_text(encoding="utf8") == receipt["run"], "level save failed")
        reopen(root, args, receipt)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=["stage", "run", "verify"])
    parser.add_argument("root", type=Path)
    parser.add_argument("--sender", type=Path)
    parser.add_argument("--editor", type=Path)
    parser.add_argument("--frames", type=int, default=3000)
    parser.add_argument("--persist", action="store_true", help="save and verify a separate offline editor reopen")
    args = parser.parse_args()
    root = args.root.resolve()
    if args.action == "stage":
        stage(root)
    else:
        if not args.sender or not args.editor:
            parser.error("run and verify require --sender and --editor")
        sender, editor = args.sender.resolve(strict=True), args.editor.resolve(strict=True)
        if args.action == "run":
            run(root, sender, editor, args.frames, args.persist)
        verify(root, sender, editor, args.persist)
        print("Unreal room snapshots verified. Native credit requires a witnessed Hub run.")
