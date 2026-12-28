# SPDX-License-Identifier: GPL-2.0-or-later
"""Negative evidence for the offline joined catalog verifier."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools/artist126/hub/catalog"))
import blender
import run


def wire(value):
    return json.dumps(value, separators=(",", ":")).encode() + b"\n"


class JoinedCatalogFailures(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        scratch = cls.enterClassContext(tempfile.TemporaryDirectory(prefix="catalogqa-test-"))
        cls.exe = Path(scratch) / "join.exe"
        run.build(cls.exe)

    def setUp(self):
        self.receiver = blender.Joined()
        self.addCleanup(self.receiver.doCleanups)
        self.receiver.setUp()
        self.receiver.exchange = self.exchange

    def submit(self, command, revision, lines=b""):
        r = self.receiver
        hello = r.sync.hello("Blender", blender.fixture.PEER, blender.fixture.PAIR)
        return subprocess.run(
            [self.exe, command, blender.fixture.PEER, r.peer["session"], r.mode, str(revision)],
            input=hello + lines, capture_output=True, timeout=20,
        )

    def exchange(self, command, revision, lines=b""):
        result = self.submit(command, revision, lines)
        self.assertEqual(result.returncode, 0, result.stderr.decode(errors="replace"))
        return result.stdout

    def refuse(self, command, revision, lines):
        result = self.submit(command, revision, lines)
        self.assertEqual(result.returncode, 1, (result.stdout, result.stderr))
        self.assertEqual(result.stdout, b"")
        self.assertTrue(result.stderr)

    def test_empty_hello_cannot_pair(self):
        result = subprocess.run(
            [self.exe, "emit", "blender-a", "socket-1", "protect", "10"],
            input=b"\n", capture_output=True, timeout=20,
        )
        self.assertEqual(result.returncode, 1)
        self.assertEqual(result.stdout, b"")

    def test_complete_json_without_lf_is_an_incomplete_receipt(self):
        r = self.receiver
        r.start(10)
        ready = bytes(r.session.outgoing)
        self.assertTrue(ready.endswith(b"\n"))
        self.refuse("ready", 10, ready[:-1])

    def test_ready_cannot_add_fields_duplicate_keys_or_move_to_another_scope(self):
        r = self.receiver
        r.start(10)
        ready = bytes(r.session.outgoing)
        value = json.loads(ready)
        mutations = (
            wire(dict(value, authority="purge")),
            ready.replace(b"{", b'{"action":"reverse",', 1),
            wire(dict(value, project="different_project")),
            wire(dict(value, destination="nested/path")),
        )
        for receipt in mutations:
            with self.subTest(receipt=receipt):
                self.refuse("ready", 10, receipt)

    def test_two_way_request_and_cancellation_require_exact_receipt_owner_and_event(self):
        r = self.receiver
        r.mode = "two_way"
        r.start(10)
        r.locally_remove()
        self.assertEqual(r.execute(r.operator("reverse", 17)), {"CANCELLED"})
        self.assertEqual(r.execute(r.operator("reverse", 17), confirm=True), {"FINISHED"})
        self.assertEqual(r.execute(r.operator("cancel")), {"FINISHED"})
        ready, request, cancel = r.session.outgoing.splitlines(keepends=True)
        self.exchange("reverse", 10, ready + request + cancel)
        for updates in ({"owner": "18"}, {"owner": "9007199254740992"},
                        {"session": "socket-2"}, {"destination": "other_destination"}):
            with self.subTest(request=updates):
                self.refuse("reverse", 10, ready + wire(dict(json.loads(request), **updates)) + cancel)
        for changed_event in ("0", "2"):
            with self.subTest(event=changed_event):
                self.refuse("reverse", 10, ready + request + wire(dict(json.loads(cancel), event=changed_event)))

    def test_complete_inventory_from_previous_session_cannot_replace_saved_inventory(self):
        r = self.receiver
        r.start(10)
        _, _, previous_session_inventory = r.frames(11)
        r.reconnect("socket-2", reopen=True)
        session, scope, current_inventory = r.frames(11)
        r.dispatch(session)
        r.dispatch(scope)
        r.snapshot()
        with self.assertRaises(ValueError):
            r.dispatch(previous_session_inventory)
        self.assertFalse(r.session.outgoing)
        self.assertIsNone(r.mirror.catalog.receipt)
        self.assertEqual(json.loads(r.col[r.sync.INVENTORY]), [10, [17]])
        self.assertIsNotNone(r.target._get(17))
        r.snapshot()
        r.dispatch(current_inventory)
        self.exchange("ready", 11, r.session.outgoing)

    def test_unlink_never_submits_a_reverse_request_after_reconnect(self):
        r = self.receiver
        r.mode = "two_way"
        r.start(10)
        r.locally_remove()
        self.assertEqual(r.missing_choice("unlink"), {"FINISHED"})
        r.reconnect("socket-2", reopen=True)
        r.start(11)
        self.assertIsNone(r.target._get(17))
        self.assertEqual(r.execute(r.operator("reverse", 17), confirm=True), {"CANCELLED"})
        self.assertEqual([message["action"] for message in r.wire()], ["ready"])


if __name__ == "__main__":
    unittest.main()
