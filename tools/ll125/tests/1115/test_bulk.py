# SPDX-License-Identifier: GPL-2.0-or-later
"""Bulk framing, cancellation and exact receipts without Blender."""
import json
import unittest
from unittest.mock import Mock
import zlib

from test_session import BOUND, stream


def frame(feature, owner, revision):
    return dict(BOUND, t="ll125_" + feature, feature=feature, owner=str(owner),
                revision=str(revision), v=1, version=1, body={})


ASSET = frame("assets", 7, 2)
ATLAS = frame("atlas", 0, 1)
PAGE = b"\x00\n\xff\x00"


class Bulk(unittest.TestCase):
    def setUp(self):
        self.target = Mock()
        self.receive = Mock(return_value=None)
        handlers = {name: (1, self.receive) for name in ("assets", "atlas")}
        self.session = stream.Session(BOUND["peer"], handlers)
        self.hello = dict(BOUND, t="ll125", v=1, ready=True)
        self.session.dispatch(self.target, self.hello, b"")

    def send(self, msg, key, binary=b"", start=0, stop=None, **changes):
        payload = json.dumps(msg).encode() + b"\n" + binary
        part = payload[start:stop]
        chunk = dict(BOUND, t="ll125_chunk", key=key, rev=msg["revision"],
                     crc=zlib.crc32(payload), total=len(payload), offset=start,
                     raw=len(part), bin=len(part), codec="raw")
        wire = stream.Stream()
        wire.feed(json.dumps(chunk | changes).encode() + b"\n" + part)
        self.session.dispatch(self.target, *wire.next_message())

    def check_ack(self, msg, status="applied"):
        self.assertEqual(json.loads(self.session.outgoing),
                         dict(BOUND, t="ll125_ack", v=1, version=1, status=status,
                              feature=msg["feature"], owner=msg["owner"], revision=msg["revision"]))
        self.session.outgoing.clear()

    def test_identity_must_match_chunk(self):
        for msg, key, rev in ((ASSET, "assets/8", "2"), (ASSET, "assets/7", "3"),
                              (ASSET, "atlas", "2"), (ATLAS, "assets/0", "1"),
                              (dict(ATLAS, owner="7"), "atlas", "1"),
                              (dict(ASSET, owner="0"), "assets/0", "2"),
                              (dict(ASSET, session="old"), "assets/7", "2")):
            with self.subTest(msg=msg, key=key, rev=rev), self.assertRaises(ValueError):
                self.send(msg, key, rev=rev)
        with self.assertRaises(ValueError):
            self.session.dispatch(self.target, ASSET, b"")
        self.receive.assert_not_called()
        self.assertFalse(self.session.outgoing)

    def test_new_revision_cancels_partial_without_ack(self):
        old = dict(ASSET, revision="1")
        self.send(old, "assets/7", stop=31)
        self.send(ASSET, "assets/7", stop=23)
        for start in (0, 31):
            with self.assertRaises(ValueError):
                self.send(old, "assets/7", start=start)
        self.receive.assert_not_called()
        self.assertFalse(self.session.outgoing)
        self.send(ASSET, "assets/7", start=23)
        self.receive.assert_called_once_with(self.target, ASSET, b"")
        self.check_ack(ASSET)

    def test_rebind_discards_partial(self):
        self.send(ATLAS, "atlas", PAGE, stop=20)
        self.session.dispatch(self.target, dict(self.hello, session="new"), b"")
        with self.assertRaises(ValueError):
            self.send(ATLAS, "atlas", PAGE, start=20, session="new")
        self.assertFalse(self.session.jobs)
        self.receive.assert_not_called()
        self.assertFalse(self.session.outgoing)

    def test_crc_failure_before_handoff_then_retry(self):
        self.send(ATLAS, "atlas", PAGE, crc=0, stop=17)
        with self.assertRaisesRegex(ValueError, "checksum"):
            self.send(ATLAS, "atlas", PAGE, crc=0, start=17)
        self.receive.assert_not_called()
        self.assertFalse(self.session.outgoing)
        updated = dict(ATLAS, revision="2")
        self.send(updated, "atlas", PAGE, stop=17)
        self.send(updated, "atlas", PAGE, start=17)
        self.receive.assert_called_once_with(self.target, updated, PAGE)
        self.check_ack(updated)

    def test_refused_bulk_returns_negative_ack(self):
        for error in (ValueError("Stale generation"), RuntimeError("Preview moved")):
            self.receive.side_effect = error
            with self.assertRaises(ValueError):
                self.send(ATLAS, "atlas", PAGE)
            self.check_ack(ATLAS, "rejected")


if __name__ == "__main__":
    unittest.main()
