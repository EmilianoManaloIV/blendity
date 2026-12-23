# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline Live Link compatibility fixtures. No editor, socket or discovery files."""
import argparse
import hashlib
import itertools
import json
import runpy
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
STREAM = ROOT / "bridges/blender/blendity_livelink/stream.py"
CAPTURE = ROOT / "tests/fixtures/livelink_stream.bin"
Stream = runpy.run_path(str(STREAM))["Stream"]
OLD, NEW = "1.2.4", "1.2.5"


def replay(data, widths=(1, 7, 2, 31)):
    """Drain the actual bridge reader after every simulated TCP read."""
    if not widths or any(type(n) is not int or n <= 0 for n in widths):
        raise ValueError("invalid read widths")
    stream = Stream()
    offset = 0
    for width in itertools.cycle(widths):
        if offset >= len(data):
            break
        stream.feed(data[offset:offset + width])
        offset += width
        while stream.pending_bytes():
            before = stream.pending_bytes()
            try:
                frame = stream.next_message()
            except (TypeError, OverflowError) as error:
                raise ValueError("invalid attachment size") from error
            if frame is None:
                break
            message, payload = frame
            if not isinstance(message, dict) or not isinstance(message.get("t"), str):
                raise ValueError("invalid message")
            size = message.get("bin", 0)
            if type(size) is not int or size != len(payload) or stream.pending_bytes() >= before:
                raise ValueError("invalid attachment")
            yield message, payload
    if stream.pending_bytes():
        raise ValueError(f"interrupted frame at byte {len(data) - stream.pending_bytes()}")


def compare(expected, actual):
    """Require exact bytes, including the last complete frame and opaque payloads."""
    if not expected:
        raise ValueError("empty reference")
    for index, pair in enumerate(itertools.zip_longest(replay(expected), replay(actual))):
        if pair[0] != pair[1]:
            raise ValueError(f"frame {index} differs")
    if expected != actual:
        raise ValueError("wire encoding differs")


def line(**message):
    return (json.dumps(message, ensure_ascii=False, separators=(",", ":")) + "\n").encode()


def client(version):
    fields = dict(t="client", app="Unity", bridge=version, caps=["skins", "lightmaps"])
    if version == NEW:
        fields["ll125"] = "1|unity-a|ready|atlas=1"
    return line(**fields)


def session(sender, request, capture):
    # Exact reference offer only. The real capability parser belongs to 1063.
    offer = json.loads(request).get("ll125")
    if sender == OLD or offer not in ("1|unity-a|ready|atlas=1", "1|unity-a|busy|atlas=1"):
        return capture
    hello, rest = capture.split(b"\n", 1)
    return hello + b"\n" + line(t="ll125", v=1, peer="unity-a", scene="room",
                               session="s1", ready="|ready|" in offer) + rest


def page_events():
    """Small, separate legacy page ordering probe for the binding oracle."""
    obj = line(t="object", id=7, name="Café", parent=0, kind="mesh", active=True,
               position=[0, 0, 0], rotation=[0, 0, 0, 1], scale=[1, 1, 1], materials=[])
    page = line(t="lightmap", page="1", width=1, height=1, directLights=[],
                mixedLights=[], bin=12) + struct.pack("<fff", 1, 0, 0)
    bind = line(t="lightmapbind", id=7, page="1", binding="1")
    drop = line(t="lightmapdrop", page="1")
    delete = line(t="delete", id=7)
    return obj, page, bind, drop, delete


def fixtures():
    capture = CAPTURE.read_bytes()
    for sender, receiver in itertools.product((OLD, NEW), repeat=2):
        name = f"{sender}-to-{receiver}"
        request = client(receiver)
        yield name + ".client", request
        yield name + ".bin", session(sender, request, capture)
    busy = client(NEW).replace(b"|ready|", b"|busy|")
    yield "busy.client", busy
    yield "busy.bin", session(NEW, busy, capture)
    obj, page, bind, drop, delete = page_events()
    yield "late-page.bin", obj + page + bind + page + drop + page + bind + delete + page + bind
    yield "deleted-owner.bin", obj + page + bind + delete + page + bind
    yield "interrupted.bin", obj + page[:-1]
    yield "bad-json.bin", b'{"t":}\n'
    yield "page.bin", page
    yield "corrupt-page.bin", page[:-1] + b"\x01"


def export(directory):
    directory.mkdir()
    manifest = {}
    for name, data in fixtures():
        (directory / name).write_bytes(data)
        manifest[name] = hashlib.sha256(data).hexdigest()
    (directory / "sha256.json").write_text(json.dumps(manifest, indent=2), encoding="utf8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(required=True, dest="command")
    commands.add_parser("export").add_argument("directory", type=Path)
    check = commands.add_parser("compare")
    check.add_argument("expected", type=Path)
    check.add_argument("actual", type=Path)
    args = parser.parse_args()
    try:
        if args.command == "export":
            export(args.directory)
        else:
            compare(args.expected.read_bytes(), args.actual.read_bytes())
    except (OSError, ValueError, TypeError, OverflowError) as error:
        parser.error(str(error))
