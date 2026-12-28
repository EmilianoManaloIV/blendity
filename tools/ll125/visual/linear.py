# SPDX-License-Identifier: GPL-2.0-or-later
"""Read the scanline subset emitted by image_libs.cpp write_exr."""
import array
import itertools
import math
import struct
import sys
import zlib

from visual import require


def unpack_zip(payload, length):
    if len(payload) == length:  # OpenEXR stores incompressible blocks verbatim.
        return payload
    codec = zlib.decompressobj()
    data = codec.decompress(payload, length + 1)
    require(codec.eof and not codec.unused_data and len(data) == length, "EXR ZIP block")
    # Undo the biased byte differences, then interleave even and odd bytes.
    reordered = bytearray(length)
    value = data[0]
    reordered[0] = value
    for i in range(1, length):
        value = (value + data[i] - 128) & 255
        reordered[i] = value
    pixels = bytearray(length)
    pixels[::2], pixels[1::2] = reordered[:length//2], reordered[length//2:]
    return pixels


def exr(path, reference_half=False):
    data = path.read_bytes()
    require(data[:8] == struct.pack("<II", 20000630, 2), "expected scanline EXR v2")
    at = 8
    attrs = {}
    while data[at]:
        end = data.index(0, at)
        name = data[at:end]
        require(name not in attrs, "duplicate EXR attribute")
        at = data.index(0, end+1)+1
        size, = struct.unpack_from("<I", data, at)
        attrs[name] = data[at+4:at+4+size]
        at += size+4
    at += 1
    require(struct.unpack("<4i", attrs[b"dataWindow"]) == (0, 0, 1919, 1079), "EXR size")
    if reference_half:
        require(attrs[b"displayWindow"] == attrs[b"dataWindow"] and attrs[b"lineOrder"] == bytes(1)
                and attrs[b"pixelAspectRatio"] == struct.pack("<f", 1), "reference EXR geometry")
    lines = {b"\x03": 16, b"\x02": 1, b"\x00": 1}[attrs[b"compression"]]
    channels = attrs[b"channels"]
    names = []
    offset = 0
    while channels[offset]:
        end = channels.index(0, offset)
        names.append(channels[offset:end])
        kind, dx, dy = struct.unpack_from("<I4xII", channels, end+1)
        require(kind in (1, 2) and dx == dy == 1, "EXR sample type")
        if offset:
            require(kind == precision, "mixed EXR precision")
        precision = kind
        offset = end+17
    require(names in ([b"B", b"G", b"R"], [b"A", b"B", b"G", b"R"]), "EXR channels")
    if reference_half:
        require(precision == 1 and offset+1 == len(channels), "reference EXR precision")
    row = struct.Struct("<1920" + ("e" if precision == 1 else "f"))
    output = array.array("f")
    for y in range(0, 1080, lines):
        position, = struct.unpack_from("<Q", data, at)
        at += 8
        actual, size = struct.unpack_from("<iI", data, position)
        require(actual == y and position+8+size <= len(data), "EXR scanline offset")
        count = min(lines, 1080-y)
        length = row.size*len(names)*count
        payload = data[position+8:position+8+size]
        if attrs[b"compression"] != b"\x00":
            payload = unpack_zip(payload, length)
        require(len(payload) == length, "EXR block length")
        plane = row.iter_unpack(payload)
        for _ in range(count):
            if len(names) == 4:
                require(all(v == 1 for v in next(plane)), "nonopaque EXR")
            b, g, r = next(plane), next(plane), next(plane)
            output.extend(itertools.chain.from_iterable(zip(r, g, b)))
    require(all(map(math.isfinite, output)), "nonfinite EXR")
    if sys.byteorder != "little":
        output.byteswap()
    return output.tobytes()
