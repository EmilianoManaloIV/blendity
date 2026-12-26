# SPDX-License-Identifier: GPL-2.0-or-later
"""Deterministic CPU calibration inputs for Blendity 1.2.6.

    py -3 -B tools/artist126/quality/a126_quality_reference.py generate NEW_DIR
    py -3 -B tools/artist126/quality/a126_quality_reference.py check SNAPSHOT.json
    py -3 -B tools/artist126/quality/a126_quality_reference.py selftest

The v1 snapshot names the source baseline. Its meshes list contains positions
in XYZ metres, ordered vertex triples, a face_slots entry per triangle, and
UV0/UV1 lists in flattened triangle-corner order. Its textures list contains
relative POSIX paths, dimensions and unassociated RGBA8 pixels (left to right,
top to bottom). Probes have an id, kind and position in XYZ metres. See
reference() for the complete schema and values.

JSON object key order and whitespace are immaterial. Array order, value types,
and canonical neighboring PNG bytes are significant. These are synthetic
inputs for CPU calibration. Captures, transfers and rendered frames require
separate evidence.
"""

import argparse
import json
import struct
import sys
import tempfile
import zlib
from pathlib import Path


def reference():
    return {
        "v": 1,
        "baseline": "727fe12adfed8370659e21271e9b94654251219c",
        "meshes": [{
            "id": "ceiling-seam",
            "positions": [[0, 2, 0], [3, 2, 0], [0, 2, 2], [4, 2, 3]],
            "triangles": [[0, 1, 2], [2, 1, 3]],
            "face_slots": [1, 0],
            "uv0": [[0, 0], [0.75, 0], [0, 0.5], [0.125, 0.75], [0.625, 0.25], [1, 1]],
            "uv1": [[0.125, 0.125], [0.375, 0.125], [0.125, 0.375],
                    [0.625, 0.625], [0.875, 0.625], [0.875, 0.875]],
        }],
        "textures": [
            {
                "path": "ceiling/pattern.png",
                "width": 3,
                "height": 2,
                "rgba": [[240, 20, 60, 255], [30, 210, 80, 255], [80, 60, 220, 64],
                         [210, 170, 30, 0], [40, 130, 180, 128], [190, 40, 150, 255]],
            },
            {
                "path": "wall/pattern.png",
                "width": 3,
                "height": 2,
                "rgba": [[25, 180, 105, 255], [150, 50, 10, 64], [30, 75, 190, 255],
                         [220, 120, 45, 255], [135, 25, 175, 0], [50, 205, 215, 128]],
            },
        ],
        "probes": [
            {"id": "reflection-a", "kind": "reflection", "position": [0.5, 1.25, 1.75]},
            {"id": "light-a", "kind": "light", "position": [2.75, 0.75, 0.25]},
        ],
    }


def _png_chunk(kind, body):
    return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))


def _png(texture):
    width, height = texture["width"], texture["height"]
    rgba = texture["rgba"]
    rows = bytearray()
    for start in range(0, len(rgba), width):
        rows.append(0)  # PNG filter type 0
        for pixel in rgba[start:start + width]:
            rows.extend(pixel)

    # One stored DEFLATE block inside a zlib stream keeps the exact bytes
    # stable across compressor versions. The v1 fixture is only 26 row bytes.
    size = len(rows)
    stored = b"\x78\x01\x01" + struct.pack("<HH", size, size ^ 0xffff)
    stream = stored + rows + struct.pack(">I", zlib.adler32(rows))
    header = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + _png_chunk(b"IHDR", header)
            + _png_chunk(b"IDAT", stream) + _png_chunk(b"IEND", b""))


def _write_new(path, data):
    with path.open("xb") as stream:
        stream.write(data)


def generate(directory):
    """Create a new fixture directory and return the path to its snapshot."""
    directory.mkdir()
    fixture = reference()
    for texture in fixture["textures"]:
        path = directory / texture["path"]
        path.parent.mkdir()
        _write_new(path, _png(texture))

    snapshot = directory / "reference.json"
    _write_new(snapshot, (json.dumps(fixture, indent=2) + "\n").encode("utf-8"))
    return snapshot


def _json_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"duplicate JSON key {key!r}")
        result[key] = value
    return result


def _invalid_constant(value):
    raise ValueError(f"nonfinite JSON value {value}")


def _compare(actual, expected, field):
    if type(actual) is not type(expected):
        raise ValueError(f"{field}: expected {type(expected).__name__}")
    if isinstance(expected, dict):
        if actual.keys() != expected.keys():
            raise ValueError(f"{field}: expected keys {', '.join(expected)}")
        for key, value in expected.items():
            _compare(actual[key], value, f"{field}.{key}")
    elif isinstance(expected, list):
        if len(actual) != len(expected):
            raise ValueError(f"{field}: expected {len(expected)} items")
        for index, value in enumerate(expected):
            _compare(actual[index], value, f"{field}[{index}]")
    elif actual != expected:
        raise ValueError(f"{field}: expected {expected!r}")


def check(snapshot):
    """Raise on an invalid v1 snapshot or a missing or changed fixture PNG."""
    with snapshot.open("rb") as stream:
        raw = stream.read(16_385)
    if len(raw) > 16_384:
        raise ValueError("snapshot exceeds 16 KiB")
    actual = json.loads(raw.decode("utf-8"), object_pairs_hook=_json_object,
                        parse_constant=_invalid_constant)
    expected = reference()
    _compare(actual, expected, "snapshot")

    for texture in expected["textures"]:
        path = snapshot.parent / texture["path"]
        canonical = _png(texture)
        with path.open("rb") as stream:
            if stream.read(len(canonical) + 1) != canonical:
                raise ValueError(f"{texture['path']}: fixture PNG differs")


def _expect_invalid(snapshot, field):
    try:
        check(snapshot)
    except ValueError as error:
        if field in str(error):
            return
        raise ValueError(f"selftest expected a {field} error, got {error}") from error
    raise ValueError(f"selftest accepted corrupted {field}")


def selftest():
    with tempfile.TemporaryDirectory() as scratch:
        snapshot = generate(Path(scratch) / "fixture")
        check(snapshot)
        for section, index, key, bad, field in (
            ("meshes", 0, "positions", [], "positions"),
            ("meshes", 0, "triangles", [[0, 2, 1], [2, 1, 3]], "triangles"),
            ("meshes", 0, "face_slots", [0, 1], "face_slots"),
            ("meshes", 0, "uv0", [], "uv0"),
            ("meshes", 0, "uv1", [], "uv1"),
            ("textures", 0, "rgba", [], "rgba"),
            ("probes", 0, "position", [0.5, 0.25, 1.75], "position"),
        ):
            damaged = reference()
            damaged[section][index][key] = bad
            snapshot.write_text(json.dumps(damaged), encoding="utf-8")
            _expect_invalid(snapshot, field)

        snapshot.write_text(json.dumps(reference()), encoding="utf-8")
        texture = snapshot.parent / "wall/pattern.png"
        texture.write_bytes(b"truncated PNG")
        _expect_invalid(snapshot, "wall/pattern.png")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("generate", help="write reference.json and PNGs to a new directory").add_argument(
        "directory", type=Path)
    commands.add_parser("check", help="validate a snapshot and its neighboring PNGs").add_argument(
        "snapshot", type=Path)
    commands.add_parser("selftest", help="run synthetic positive and corruption controls")
    args = parser.parse_args(argv)

    try:
        if args.command == "generate":
            generate(args.directory)
            print("Reference v1 generated")
        elif args.command == "check":
            check(args.snapshot)
            print("Reference v1 matched")
        else:
            selftest()
            print("Reference v1 selftest passed")
    except (ValueError, OSError, RecursionError) as error:
        print(f"{args.command}: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
