# SPDX-License-Identifier: GPL-2.0-or-later
"""Receiver wire tests with the real surface handler and a short-writing socket."""
import json
from types import SimpleNamespace
import unittest
from unittest.mock import Mock

from test_session import BOUND, load, stream

surfaces = load("surfaces")
SURFACE = dict(key=9, surface=dict(version=1, model="unlit"))
FRAME = dict(BOUND, t="ll125_materials", feature="materials", owner="3", revision="2",
             v=1, version=1, body=SURFACE)


def ack(revision, status="applied"):
    return dict(BOUND, t="ll125_ack", feature="materials", owner="3", revision=str(revision),
                v=1, version=1, status=status)


class Wire(unittest.TestCase):
    def setUp(self):
        mesh = SimpleNamespace(type="MESH", data=SimpleNamespace(uv_layers=[]))
        self.target = SimpleNamespace(_get={3: mesh}.get, slots={3: [9]}, textures={})
        self.link = stream.Session(BOUND["peer"], surfaces.LL125_HANDLERS)
        self.hello = dict(BOUND, t="ll125", v=1, ready=True)
        self.send(self.hello)

    def send(self, frame):
        self.link.dispatch(self.target, frame, b"")

    def drain(self):
        output = bytearray()

        def write(data):
            output.extend(data[:13])
            return min(len(data), 13)

        sock = Mock()
        sock.send.side_effect = write
        for _ in range(128):
            if self.link.flush(sock):
                break
        else:
            self.fail("Return queue failed to drain")
        if output:
            self.assertTrue(output.endswith(b"\n"))
        return [json.loads(line) for line in output.splitlines()]

    def test_aliases_and_short_writes(self):
        self.send(dict(BOUND, t="ll125_material", feature="materials", owner="3", id=3,
                       revision=1, v=1, **SURFACE))
        self.assertEqual(self.target.surfaces125[9][2], 1)
        self.send(FRAME)
        self.assertEqual(self.target.surfaces125[9][2], 2)
        blocked = Mock()
        blocked.send.side_effect = BlockingIOError
        self.assertFalse(self.link.flush(blocked))
        self.assertEqual(self.drain(), [ack(1), ack(2)])
        self.assertEqual(self.drain(), [])

    def test_stale_binding_cannot_create_receipt(self):
        self.send(dict(self.hello, session="s2"))
        with self.assertRaises(ValueError):
            self.send(FRAME)
        self.assertFalse(hasattr(self.target, "surfaces125"))
        self.assertEqual(self.drain(), [])
        self.send(dict(FRAME, session="s2"))
        self.assertEqual(self.drain(), [dict(ack(2), session="s2")])

    def test_pending_receipt_cannot_cross_session(self):
        self.send(FRAME)
        with self.assertRaises(ConnectionError):
            self.send(dict(self.hello, session="s2"))
        self.assertEqual(self.link.binding, BOUND)
        self.assertEqual(self.drain(), [ack(2)])

    def test_reject_conflicting_versions_then_retry(self):
        for fields in (dict(version=2), dict(v=2), dict(version=True)):
            with self.subTest(fields=fields):
                with self.assertRaises(ValueError):
                    self.send(FRAME | fields)
                self.assertFalse(hasattr(self.target, "surfaces125"))
                self.assertEqual(self.drain(), [ack(2, "rejected")])
        self.send(FRAME)
        self.assertEqual(self.drain(), [ack(2)])

    def test_unmatched_slot_is_rejected(self):
        with self.assertRaises(ValueError):
            self.send(dict(FRAME, body=dict(SURFACE, key=8)))
        self.assertEqual(self.drain(), [ack(2, "rejected")])


if __name__ == "__main__":
    unittest.main()
