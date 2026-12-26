# SPDX-License-Identifier: GPL-2.0-or-later
"""Lighting records and disposable PNGs for the Blender receiver fixtures."""
import struct
import zlib

OWNER = "17"
PEER = "blender-" + "a" * 32
BINDING = dict(peer=PEER, scene="lighting-room", session="s1")
HELLO = dict(t="ll125", v=1, ready=True, **BINDING)
GROUP = dict(type="probe_group", positions=[[2, 1, -3], [0, 4, 8]], enabled=False,
             dering=dict(mode=2, width=6), sh=[[.1] * 27, [-.1] * 27])
REFLECTION = dict(type="probe", owner=OWNER, kind=1, revision="3", position=[1, 2, 3],
                  forward=[0, 0, 1], up=[0, 1, 0], center=[2, 4, 5], size_m=[2, 4, 6],
                  projection=True, blend_m=.5, intensity=2, mode=1,
                  importance=4, resolution=128, near_m=.2, far_m=20, hdr=True, mask=-1, **{"global": False})


def lighting(body, revision, *, owner=OWNER, **binding):
    return dict(t="ll125_lights", feature="lights", v=1, version=1, owner=owner,
                revision=str(revision), body=body, **(BINDING | binding))


def png(rgb):
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 1, 1, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(bytes((0, *rgb, 255)))) + chunk(b"IEND", b""))


def material(key, role, path, texture=None, non_color=False, name=None):
    maps = {role: dict(path=str(path), texture=texture, non_color=non_color)}
    return dict(t="material", key=key, name=name or f"Lighting fixture {key}", maps=maps)
