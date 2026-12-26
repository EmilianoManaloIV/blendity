# SPDX-License-Identifier: GPL-2.0-or-later
"""Round 1331. Generate a real room, simulating only the native sender."""
from datetime import datetime, timedelta, timezone
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools/artist126/hub/paired/sender"))
import pairbase
sys.path.pop(0)

PROJECT, BRANCH, SCENE = ("a" * 32, "b" * 32, "c" * 32)
CODE = "/".join((PROJECT, BRANCH, SCENE))


class ProtectedRoom(unittest.TestCase):
    def setUp(self):
        scratch = Path(self.enterContext(tempfile.TemporaryDirectory())).resolve()
        self.root = scratch / "sender"
        self.exe = scratch / "mock.exe"
        self.exe.write_bytes(b"offline")
        self.project = self.root / "project"
        self.receipt = self.root / "receipt.json"
        self.connect = self.root / "connect.json"
        self.discovery = self.root / "prefs/livelink.json"
        grant = datetime.now(timezone.utc) + timedelta(minutes=5)
        self.enterContext(patch.dict(os.environ, ROOM126_SLOT_END=grant.isoformat(),
                                     BLENDITY_PROJECT=str(scratch), BLENDITY_TRASH=str(scratch)))
        self.child = Mock(pid=222)
        self.child.poll.return_value = None
        self.child.wait.return_value = 0
        self.record = dict(app="Blendity", protocol="blendity-livelink/1", scene="room",
                           port=50912, pid=222)
        self.marker, self.branch, self.response = SCENE, BRANCH, "PAIR126 " + CODE
        self.real_process = subprocess.Popen
        self.enterContext(patch.object(subprocess, "Popen", self.launch))
        self.enterContext(patch("socket.socket", side_effect=AssertionError("no network")))

    def launch(self, args, **kwargs):
        if args[0] == sys.executable and Path(args[2]).name == "a126_room_fixture.py":
            return self.real_process(args, **kwargs)
        self.assertEqual(args[0], self.exe)
        self.args, self.options = args, kwargs
        self.discovery.write_text(json.dumps(self.record))
        identity = self.project / "room.scene.ll125/identity"
        identity.parent.mkdir()
        identity.write_text(self.marker)
        ledger = self.root / "prefs/ll126-revisions/key/Blendity.local.settings"
        ledger.parent.mkdir(parents=True)
        ledger.write_text(f"revision126\n{self.project}\n{PROJECT}\n1\nstandalone {self.branch}\nend 2\n",
                          encoding="utf-8")
        kwargs["stdout"].write((self.response + "\n").encode())
        kwargs["stdout"].flush()
        return self.child

    def test_protected_local_pairing_and_clean_receipt(self):
        def exit_cleanly(timeout):
            self.child.poll.return_value = 0
            return 0

        self.child.wait.side_effect = exit_cleanly
        with pairbase.start(self.root, self.exe, 12345) as info:
            self.assertEqual(self.options["cwd"], self.project)
            for key, folder in zip(("PROJECT", "PREFS_DIR", "CACHE_DIR", "TRASH"),
                                   ("project", "prefs", "cache", "trash")):
                self.assertEqual(Path(self.options["env"]["BLENDITY_" + key]), self.root / folder)
            scene = self.project / "room.scene"
            self.assertIn("--headless-screenshot", self.args)
            self.assertEqual(self.args[self.args.index("--frames") + 1], "12345")
            self.assertEqual([self.args[i+1] for i, arg in enumerate(self.args) if arg == "--cmd"],
                             ["open " + scene.as_posix(), "blockout wait", "livelink identity enable",
                              "livelink start 0", "livelink pair enable"])
            self.assertEqual(info, dict(v=1, run=info["run"], sender=222, port=50912, pair126=CODE,
                                        project=PROJECT, branch=BRANCH, scene=SCENE, mode="protect"))
            self.assertRegex(info["run"], "^[0-9a-f]{32}$")
            self.assertEqual(json.loads(self.connect.read_bytes()), info)
            self.assertFalse(self.receipt.exists())
            pairbase.check(info)
        receipt = json.loads(self.receipt.read_bytes())
        self.assertEqual(receipt, dict(info, frames=12345, exit=0, hashes=receipt["hashes"]))
        for path in (scene, self.exe, *self.project.rglob("*.png")):
            self.assertEqual(receipt["hashes"][str(path)], hashlib.sha256(path.read_bytes()).hexdigest())
        self.child.kill.assert_not_called()
        with self.assertRaises(RuntimeError):
            pairbase.check(info)

    def test_no_start_without_fresh_isolated_root_and_valid_budget(self):
        def refuse(error, frames=10):
            with self.assertRaises(error), pairbase.start(self.root, self.exe, frames):
                self.fail("unexpected launch")
            self.assertFalse(self.connect.exists())

        for bad in (True, 0, 1000001, float("nan")):
            refuse(ValueError, bad)
        self.root.mkdir()
        refuse(FileExistsError)
        self.root = self.root.parent / "other"
        (self.root.parent / "project.godot").touch()
        refuse(ValueError)
        os.environ.pop("ROOM126_SLOT_END")
        refuse(ValueError)
        os.environ["ROOM126_SLOT_END"] = "2001-01-01T00:00:00Z"
        refuse(TimeoutError)
        self.assertFalse(self.root.exists())

    def reject_start(self):
        with self.assertRaises((ValueError, RuntimeError)), pairbase.start(self.root, self.exe):
            self.fail("unverified pairing published")
        self.assertFalse(self.connect.exists())
        self.assertFalse(self.receipt.exists())
        self.child.wait.assert_called()

    def test_unrelated_sender(self):
        self.record["pid"] += 1
        self.reject_start()

    def test_wrong_saved_identity(self):
        self.marker = PROJECT
        self.reject_start()

    def test_wrong_revision_branch(self):
        self.branch = PROJECT
        self.reject_start()

    def test_discovery_without_local_pairing(self):
        self.response = "legacy"
        self.child.poll.return_value = 0
        self.reject_start()
        self.child.kill.assert_not_called()

    def delayed_pairing(self, seconds, budget):
        # Simulate a suspended polling thread waking as the sender flushes its line.
        clock = self.enterContext(patch.object(pairbase, "time"))
        clock.monotonic.return_value = 1000
        self.enterContext(patch.object(pairbase, "_remaining", return_value=budget))
        timer = self.enterContext(patch.object(pairbase, "Timer"))
        response, self.response = self.response, "opening GPU"

        def wake(interval):
            self.assertEqual(clock.monotonic.return_value, 1000)
            clock.monotonic.return_value += seconds
            log = self.options["stdout"]
            log.write((response + "\n").encode())
            log.flush()

        clock.sleep.side_effect = wake
        return timer

    def test_cold_sender_can_pair_before_three_minutes(self):
        timer = self.delayed_pairing(179, 240)
        with pairbase.start(self.root, self.exe) as info:
            self.assertEqual(info["pair126"], CODE)
        self.assertTrue(self.receipt.exists())
        timer.assert_called_once_with(240, self.child.kill)
        timer.return_value.start.assert_called_once()
        timer.return_value.cancel.assert_called_once()

    def test_editor_lost_during_sender_startup(self):
        self.delayed_pairing(179, 240)
        guard = Mock(side_effect=[None, RuntimeError("editor exited")])
        with self.assertRaisesRegex(RuntimeError, "editor exited"), pairbase.start(
                self.root, self.exe, check_peer=guard):
            self.fail("paired after editor exit")
        pairbase.time.sleep.assert_not_called()
        self.child.kill.assert_called_once()
        self.child.wait.assert_called_once()
        self.assertFalse(self.connect.exists())
        self.assertFalse(self.receipt.exists())

    def assert_startup_timeout(self, seconds, budget):
        self.delayed_pairing(seconds, budget)
        with self.assertRaisesRegex(RuntimeError, "no live PAIR126 response"), pairbase.start(self.root, self.exe):
            self.fail("late pairing accepted")
        self.child.kill.assert_called_once()
        self.child.wait.assert_called_once()
        self.assertFalse(self.connect.exists())
        self.assertFalse(self.receipt.exists())

    def test_cold_sender_rejected_at_three_minutes(self):
        self.assert_startup_timeout(180, 240)

    def test_short_slot_limits_cold_sender(self):
        self.assert_startup_timeout(35, 35)

    def test_receiver_error_reaps_child(self):
        with self.assertRaisesRegex(RuntimeError, "capture"), pairbase.start(self.root, self.exe):
            raise RuntimeError("capture failed")
        self.child.kill.assert_called_once()
        self.child.wait.assert_called_once()
        self.assertFalse(self.receipt.exists())

    def test_changed_runtime_discovery(self):
        with self.assertRaises(RuntimeError), pairbase.start(self.root, self.exe) as info:
            self.discovery.write_text(json.dumps(dict(self.record, port=3000)))
            pairbase.check(info)
            self.fail("stale endpoint accepted")
        self.assertFalse(self.receipt.exists())

    def test_changed_room_map(self):
        with self.assertRaises(RuntimeError), pairbase.start(self.root, self.exe):
            (self.project / "Assets/room/wall/normal.png").write_bytes(b"changed")
        self.assertFalse(self.receipt.exists())

    def test_timeout_reaps_child(self):
        self.child.wait.side_effect = [subprocess.TimeoutExpired("mock", 1), 1]
        with self.assertRaises(subprocess.TimeoutExpired), pairbase.start(self.root, self.exe):
            pass
        self.child.kill.assert_called_once()
        self.assertEqual(self.child.wait.call_count, 2)
        self.assertFalse(self.receipt.exists())

    def test_receiver_cannot_substitute_run_or_sender(self):
        with self.assertRaises(RuntimeError), pairbase.start(self.root, self.exe) as info:
            with self.assertRaises(RuntimeError):
                pairbase.check(dict(info, run="fake"))
            info["sender"] += 1
        self.assertFalse(self.receipt.exists())

    def test_unsuccessful_exit_cannot_issue_receipt(self):
        self.child.wait.return_value = 1
        with self.assertRaises(RuntimeError), pairbase.start(self.root, self.exe):
            pass
        self.assertFalse(self.receipt.exists())

    def test_offline_verification_requires_complete_matching_evidence(self):
        with pairbase.start(self.root, self.exe):
            pass
        os.environ.pop("ROOM126_SLOT_END")
        receipt = json.loads(self.receipt.read_bytes())
        self.assertEqual(pairbase.verify(self.root, self.exe), receipt)
        hashes = receipt["hashes"].copy()
        del hashes[str(self.project / "Assets/room/wall/normal.png")]
        for change in (dict(run="0" * 32), dict(mode="replace"), dict(exit=1),
                       dict(sender=111), dict(hashes=hashes)):
            with self.subTest(change=list(change)):
                self.receipt.write_text(json.dumps(dict(receipt, **change)))
                with self.assertRaises(ValueError):
                    pairbase.verify(self.root, self.exe)
        self.receipt.write_text(json.dumps(receipt))
        self.exe.write_bytes(b"other")
        with self.assertRaises(ValueError):
            pairbase.verify(self.root, self.exe)

    def test_changed_connection_record_prevents_receipt(self):
        with self.assertRaisesRegex(RuntimeError, "connection record"), pairbase.start(self.root, self.exe) as info:
            self.connect.write_text(json.dumps(dict(info, run="0" * 32)))
        self.assertFalse(self.receipt.exists())
