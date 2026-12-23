"""Synthetic controls for the gallery-specific receipt supplement."""
import json
from pathlib import Path
import tempfile
import unittest

import receipts as r


class Receipts(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.prefix = Path(temp.name) / "blender-1"
        self.conn = dict(peer="b", scene="room", session="after")
        self.hello = dict(bridge="1.2.5", ll125="1|b|ready|lights=1,environment=1,ack=1")
        binding = dict(self.conn, feature="lights", owner="0", revision="1")
        self.ack = dict(binding, t="ll125_ack", status="applied")
        self.send = dict(binding, t="ll125_lights",
                         body=dict(type="environment", mode=0, hdri_asset="0"))

    def inspect(self, sent=True, returned=True):
        self.prefix.with_suffix(".client").write_text(json.dumps(self.hello))
        wire = b'{"t":"world","mode":"gradient"}\n{"t":"image","bin":3}\nabc'
        if sent:
            wire += json.dumps(self.send).encode() + b"\n"
        self.prefix.with_suffix(".bin").write_bytes(wire)
        self.prefix.with_suffix(".returns").write_text(json.dumps(self.ack) if returned else "")
        return r.session(self.prefix, self.conn)

    def test_rejection_omission_and_recovery(self):
        self.assertEqual(self.inspect()["receipt"], "applied")
        self.assertEqual(self.inspect(returned=False)["receipt"], "unconfirmed")
        self.assertEqual(self.inspect(False, False)["receipt"], "not sent")
        self.ack["status"] = "rejected"
        self.assertEqual(self.inspect()["receipt"], "rejected")
        self.ack["status"] = "applied"
        self.assertEqual(self.inspect()["receipt"], "applied")

    def test_duplicate_status_and_truncated_payload(self):
        self.inspect()
        self.prefix.with_suffix(".returns").write_text('{"status":"rejected",' + json.dumps(self.ack)[1:])
        with self.assertRaisesRegex(ValueError, "duplicate"):
            r.session(self.prefix, self.conn)
        self.inspect()
        with self.prefix.with_suffix(".bin").open("ab") as wire:
            wire.write(b'{"t":"image","bin":100}\nabc')
        with self.assertRaisesRegex(ValueError, "truncated"):
            r.session(self.prefix, self.conn)

    def test_stale_ack_after_reconnect(self):
        self.ack["session"] = "before"
        with self.assertRaisesRegex(ValueError, "unmatched"):
            self.inspect()

    def test_applied_without_explicit_offer(self):
        self.hello["ll125"] = "1|b|ready|lights=1,ack=1"
        self.assertFalse(self.inspect()["offered"])

    def test_stale_revision_and_incomplete_gallery(self):
        report = dict(scope="partial native inspections only", revision="a"*40, cases={})
        with self.assertRaisesRegex(ValueError, "revision"):
            r.summarize(None, "b"*40, report)
        with self.assertRaisesRegex(ValueError, "ten scenes"):
            r.summarize(None, "a"*40, report)


if __name__ == "__main__":
    unittest.main()
