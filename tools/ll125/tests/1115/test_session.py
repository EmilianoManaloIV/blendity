# SPDX-License-Identifier: GPL-2.0-or-later
"""1115 CPU acceptance. Legacy frames pass, only bound complete transfers reach handlers."""
import importlib.util
import json
from pathlib import Path
import unittest
from unittest.mock import Mock
import zlib


def load(name):
    root = Path(__file__).resolve().parents[4] / "bridges/blender/blendity_livelink"
    spec = importlib.util.spec_from_file_location(name, root / (name + ".py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


stream = load("stream")
discovery = load("discovery")
BOUND = dict(peer="blender-a", scene="room", session="s1")
LIGHT = dict(BOUND, t="ll125_lights", feature="lights", v=1, owner="42", revision="1")
HEADER = json.dumps(LIGHT).encode() + b"\n"
DATA = HEADER + b"X" * 200


class Receiver(unittest.TestCase):
    def setUp(self):
        self.target = Mock()
        self.receive = Mock()
        self.link = stream.Session("blender-a", {"lights": (1, self.receive)})

    def send(self, msg, data=b""):
        self.link.dispatch(self.target, msg, data)

    def bind(self, **fields):
        self.send(dict(BOUND, t="ll125", v=1, ready=True) | fields)

    def chunk(self, part, **fields):
        frame = dict(BOUND, t="ll125_chunk", key="v1/room/asset/a", rev="1", codec="raw",
                     offset=0, raw=len(part), total=len(DATA), crc=zlib.crc32(DATA), bin=len(part))
        self.send(frame | fields, part)

    def test_legacy_and_offer(self):
        line = discovery.hello("Blender", "blender-a", {"transport": 1, "lights": 1})
        self.assertLess(len(line.rstrip(b"\n")), 512)
        offer = json.loads(line)
        self.assertEqual(offer.pop("ll125"), "1|blender-a|ready|lights=1,transport=1")
        self.assertEqual(offer, json.loads(discovery.hello("Blender")))
        self.assertEqual(offer["bridge"], "1.2.5")
        old = dict(t="mesh", id=7, bin=3)
        wire = stream.Stream()
        wire.feed(json.dumps(old).encode() + b"\nA")
        self.assertIsNone(wire.next_message())
        wire.feed(b"\nC")
        self.send(*wire.next_message())
        self.target.apply.assert_called_once_with(old, b"A\nC")

    def test_wrong_session_and_unsupported_features(self):
        with self.assertRaises(ValueError):
            self.send(LIGHT)
        self.bind()
        for key, value in (("scene", "other"), ("session", "s2"), ("peer", "b"),
                           ("v", True), ("v", 2), ("feature", "edits")):
            with self.subTest(key=key), self.assertRaises(ValueError):
                self.send(LIGHT | {key: value})
        self.send(LIGHT)
        self.receive.assert_called_once_with(self.target, LIGHT, b"")
        self.target.apply.assert_not_called()

    def test_raw_then_compressed(self):
        self.bind()
        self.chunk(HEADER)
        self.receive.assert_not_called()
        self.chunk(bytes([200, 88]), codec="rle", offset=len(HEADER), raw=200)
        self.receive.assert_called_once_with(self.target, LIGHT, b"X" * 200)

    def test_rebinding_discards_partial_and_busy_disables(self):
        self.bind()
        self.chunk(HEADER)
        self.bind(ready=False)
        with self.assertRaises(ValueError):
            self.send(LIGHT)
        self.bind(session="s2")
        with self.assertRaises(ValueError):
            self.chunk(b"X" * 200, offset=len(HEADER), session="s2")
        self.send(LIGHT | dict(session="s2"))
        self.assertEqual(self.receive.call_count, 1)

    def test_corruption_and_recovery(self):
        self.bind()
        stale = DATA.replace(b'"s1"', b'"s2"')
        for part, fields in [(stale, dict(crc=zlib.crc32(stale))), (DATA, dict(crc=0)),
                             (b"\0X", dict(codec="rle")), (b"X", dict(offset=1)),
                             (b"x", dict(total=(64 << 20) + 1))]:
            with self.subTest(fields=fields), self.assertRaises(ValueError):
                self.chunk(part, **fields)
        self.receive.assert_not_called()
        self.chunk(DATA)
        self.receive.assert_called_once_with(self.target, LIGHT, b"X" * 200)

    def test_stale_replacement_preserves_prefix(self):
        self.bind()
        self.chunk(HEADER, rev="10")
        for rev in ("0", "9", "18446744073709551616"):
            with self.assertRaises(ValueError):
                self.chunk(DATA, rev=rev)
        with self.assertRaises(ValueError):
            self.chunk(b"Z" * 200, offset=len(HEADER), rev="10")
        self.chunk(b"X" * 200, offset=len(HEADER), rev="10")
        self.receive.assert_called_once_with(self.target, LIGHT, b"X" * 200)

    def test_bad_frames(self):
        for line in (b'{"t":"ll125","session":"a","session":"b"}',
                     b'{"t":"ll125_chunk","bin":65537}', b'{"t":"mesh","bin":-1}'):
            wire = stream.Stream()
            wire.feed(line + b"\n")
            with self.subTest(line=line), self.assertRaises(ValueError):
                wire.next_message()


if __name__ == "__main__":
    unittest.main()
