# SPDX-License-Identifier: GPL-2.0-or-later
"""Build shared receiver cases and serve them to an isolated Live Link client."""
import argparse
import json
import math
from pathlib import Path
import shutil
import socket
import sys
import zipfile

from oracle import expected

ROOT = Path(__file__).resolve().parents[3]
SCENES = ("lobby", "courtyard", "disconnected", "stairs", "floors", "mansion", "stress")
# Receiver source within bridges/<engine>, relative destination in a fresh scratch project.
PACKAGES = {
    "unity": ("com.blendity.livelink", "Packages/com.blendity.livelink"),
    "unreal": ("BlendityLiveLink", "Plugins/BlendityLiveLink"),
    "godot": ("addons/blendity_livelink", "addons/blendity_livelink"),
    "blender": ("blendity_livelink", "blendity_livelink"),
}


def unique(pairs):
    obj = dict(pairs)
    if len(obj) != len(pairs):
        raise ValueError("duplicate JSON key")
    return obj


def read(path):
    return json.loads(path.read_text(encoding="utf-8"), object_pairs_hook=unique)


def encode(value):
    return (json.dumps(value, allow_nan=False, separators=(",", ":")) + "\n").encode()


def identifier(value):
    return (isinstance(value, str) and value.isascii() and value.isdecimal()
            and len(value) <= 20 and not value.startswith("0") and int(value) < 2**64)


def compare(reference, observed):
    """Identity and order are exact. Only normalized influence allows error."""
    keys = {"owners", "events", "actions", "weights"}
    for trace in (reference, observed):
        if not isinstance(trace, dict) or set(trace) != keys or any(
                not isinstance(trace[k], list) for k in keys):
            raise ValueError("incomplete trace")
        owners = trace["owners"]
        if not owners and any(trace[k] for k in ("events", "weights", "actions")):
            raise ValueError("observations without owners")
        if not all(map(identifier, owners)):
            raise ValueError("invalid owners")
        if owners != sorted(set(owners), key=int):
            raise ValueError("duplicate or unordered owners")
        for field, length in (("events", 4), ("actions", 5)):
            seen = set()
            for row in trace[field]:
                if (not isinstance(row, list) or len(row) != length or
                        type(row[0]) is not int or row[0] < 0 or
                        not all(map(identifier, row[1:3])) or row[3] not in ("Enter", "Exit") or
                        (length == 5 and (not isinstance(row[4], str) or not row[4])) or
                        tuple(row) in seen):
                    raise ValueError(f"invalid or repeated {field} row")
                seen.add(tuple(row))
        seen = set()
        for row in trace["weights"]:
            if (not isinstance(row, list) or len(row) != 3 or
                    not all(map(identifier, row[:2])) or
                    not isinstance(row[2], list) or not row[2] or tuple(row[:2]) in seen):
                raise ValueError("invalid weight row")
            seen.add(tuple(row[:2]))
            for value in row[2]:
                if type(value) not in (int, float) or not 0 <= value <= 1:
                    raise ValueError("invalid weight")
    for key in ("owners", "events", "actions"):
        if encode(reference[key]) != encode(observed[key]):
            raise ValueError(f"{key} differ")
    if len(reference["weights"]) != len(observed["weights"]):
        raise ValueError("weight row count differs")
    for a, b in zip(reference["weights"], observed["weights"]):
        if a[:2] != b[:2] or len(a[2]) != len(b[2]):
            raise ValueError("sample identity or length differs")
        for tick, (x, y) in enumerate(zip(a[2], b[2])):
            if abs(x - y) > 0.01 + 1e-15:
                raise ValueError(f"{a[:2]} tick {tick}: expected {x}, got {y}")


def member(box):
    lo, hi = box["bounds"][:3], box["bounds"][3:]
    center = [(a + b) / 2 for a, b in zip(lo, hi)]
    half = [(b - a) / 2 for a, b in zip(lo, hi)]
    return dict(id=box["part"], owner=box["owner"], shape="box", enabled=True,
                source="0", part="0", half=half,
                local=[1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, *center, 1])


def chunks(scene, size=64):
    boxes = {b["part"]: member(b) for b in scene["boxes"]}
    audio = dict(id="42", label="Quiet", purpose="audio", version=1, key="unbound",
                 fields={"gain": dict(type="number", value=0.5)})
    for group in scene["groups"]:
        members = [boxes[p] for p in group["parts"]]
        count = max(1, math.ceil(len(members) / size))
        for i in range(count):
            yield dict(t="vg1", op="set", group=group["id"], seq="1", index=i,
                       count=count, name=scene["name"], enabled=True, priority=0,
                       weight=1, distance=1, transition=0, mask=4294967295, actors=True,
                       cameras=True, listeners=True, color=[1, 0, 0, 1], profiles=["42"],
                       effects=[audio], members=members[i * size:(i + 1) * size])


def negative(lobby):
    complete, = chunks(lobby)
    first, second = chunks(lobby, 1)
    members = complete["members"]
    variants = {
        "first": first, "second": second, "new-first": dict(first, seq="2"),
        "complete": complete,
        "remove": dict(t="vg1", group=complete["group"], seq="2", op="remove"),
        "duplicate-member": dict(complete, members=[members[0]] * 2),
        "orphan": dict(complete, members=[dict(m, owner="999") for m in members]),
        "disabled-members": dict(complete, members=[dict(m, enabled=False) for m in members]),
    }
    for name, steps in read(ROOT / "tests/fixtures/vg124-wire/negative.json").items():
        if not name.isascii() or not name.replace("-", "").isalpha():
            raise ValueError("invalid case name")
        yield name, [variants[s] for s in steps]


def write_case(out, name, trace, records):
    owners = trace["owners"]
    header = [dict(t="hello", protocol="blendity-livelink/1", app="Blendity",
                   axes="gltf", units="m"),
              dict(t="sync", scene=name, objects=len(owners), playing=False)]
    for owner in owners:
        header.append(dict(t="object", id=int(owner), name="Owner " + owner,
                           parent=0, kind="empty", active=True, position=[0, 0, 0],
                           rotation=[0, 0, 0, 1], scale=[1, 1, 1], materials=[]))
    header.append(dict(t="sync_end"))
    wire = b"".join(map(encode, records))
    (out / (name + ".json")).write_bytes(encode(trace))
    (out / (name + ".jsonl")).write_bytes(wire)
    (out / (name + ".stream")).write_bytes(b"".join(map(encode, header)) + wire)


def generate(sources, out):
    cases = {}
    for name in SCENES:
        scene = read(sources / (name + ".json"))
        trace = expected(scene)
        if scene["name"] != name or scene["expected"] != {
                k: trace[k] for k in ("events", "weights")}:
            raise ValueError(f"{name}: reference mismatch")
        cases[name] = trace, list(chunks(scene))
    for name, records in negative(read(sources / "lobby.json")):
        cases[name] = dict(owners=cases["lobby"][0]["owners"], actions=[],
                           events=[], weights=[]), records
    out.mkdir(parents=True)
    for name, (trace, records) in cases.items():
        write_case(out, name, trace, records)


def package(engine, out):
    folder, target = PACKAGES[engine]
    src = ROOT / "bridges" / engine / folder
    if not src.is_dir() or src.resolve() in out.resolve().parents:
        raise ValueError("require a bridge source and separate output")
    out.mkdir(parents=True)
    stage = out / "project"
    shutil.copytree(src, stage / target, ignore=shutil.ignore_patterns(
        "__pycache__", "*.pyc", "Binaries", "Intermediate", ".godot", "Saved"))
    sys.path.insert(0, str(ROOT / "tools"))
    try:
        import package_bridges
    finally:
        sys.path.pop(0)
    archive = out / (engine + ".zip")
    package_bridges.write_zip(archive, [(file.relative_to(stage).as_posix(), file.read_bytes())
                                        for file in sorted(stage.rglob("*")) if file.is_file()])
    with zipfile.ZipFile(archive) as z:
        if not any(not item.is_dir() for item in z.infolist()) or z.testzip():
            raise ValueError("invalid package")


def deliver(conn, engine, stream):
    hello, body = stream.split(b"\n", 1)
    if json.loads(hello, object_pairs_hook=unique).get("t") != "hello":
        raise ValueError("expected generated Live Link stream")
    types = [json.loads(line, object_pairs_hook=unique)["t"] for line in body.splitlines()]
    if not types or types[0] != "sync" or "sync_end" not in types:
        raise ValueError("incomplete sync")
    conn.sendall(hello + b"\n")
    with conn.makefile("rb") as reader:
        line = reader.readline(513)
        if len(line) > 512 or not line.endswith(b"\n"):
            raise ValueError("invalid client hello")
        client = json.loads(line, object_pairs_hook=unique)
        if client.get("t") != "client" or not client.get("app", "").lower().startswith(engine):
            raise ValueError("unexpected client")
        if "vg1" in types and not (type(client.get("vg")) is int and client["vg"] == 1):
            raise ValueError("client did not offer vg1")
        conn.sendall(body)
        print("Sent stream. Capture observations before disconnect.", flush=True)
        while reader.read(1):
            pass


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    gen = commands.add_parser("generate")
    gen.add_argument("--sources", type=Path, default=ROOT / "tests/fixtures/vg124")
    pack = commands.add_parser("package")
    replay = commands.add_parser("replay")
    for cmd in (gen, pack):
        cmd.add_argument("--out", type=Path, required=True)
    for cmd in (pack, replay):
        cmd.add_argument("engine", choices=PACKAGES)
    replay.add_argument("stream", type=Path)
    replay.add_argument("--port", type=int, required=True)
    check = commands.add_parser("compare")
    check.add_argument("reference", type=Path)
    check.add_argument("observed", type=Path)
    args = parser.parse_args()
    if args.command == "generate":
        generate(args.sources, args.out)
    elif args.command == "package":
        package(args.engine, args.out)
    elif args.command == "compare":
        compare(read(args.reference), read(args.observed))
    else:
        data = args.stream.read_bytes()
        with socket.socket() as server:
            server.bind(("127.0.0.1", args.port))
            server.listen(1)
            server.settimeout(300)
            print("Listening on", server.getsockname(), flush=True)
            conn, _ = server.accept()
            with conn:
                conn.settimeout(300)
                deliver(conn, args.engine, data)


if __name__ == "__main__":
    main()
