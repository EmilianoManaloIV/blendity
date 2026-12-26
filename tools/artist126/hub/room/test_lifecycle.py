# SPDX-License-Identifier: GPL-2.0-or-later
"""Child process failure and capture scheduling tests. Launch no editor."""

from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import Mock, call, patch

import smoke


class LifecycleTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(dir=smoke.HERE)
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.sender = Mock(pid=321)
        self.unity = Mock(pid=123)
        for process in (self.sender, self.unity):
            process.poll.return_value = None
            process.wait.side_effect = [subprocess.TimeoutExpired("child", 5), 0]

    def test_unity_timeout_before_entry_point(self):
        with patch.object(smoke, "prepare"), patch.object(smoke, "hashes", return_value={}), \
                patch.object(smoke.subprocess, "Popen", return_value=self.unity), \
                patch.object(smoke, "wait", side_effect=TimeoutError("ready")):
            with self.assertRaisesRegex(TimeoutError, "ready"):
                smoke.run(self.root, Path(smoke.__file__), Path(smoke.__file__), 3000)
        self.assertTrue((self.root / "abort").is_file())
        self.unity.terminate.assert_called_once_with()
        self.assertEqual(self.unity.wait.call_args_list, [call(timeout=5)] * 2)
        self.unity.kill.assert_not_called()

    def test_sender_discovery_timeout_reaps_both_owned_children(self):
        timeout = subprocess.TimeoutExpired("sender", 5)
        self.sender.wait.side_effect = [timeout, timeout, 1]
        self.unity.wait.side_effect = [0]  # Graceful response to the abort file.
        with patch.object(smoke.subprocess, "Popen", side_effect=[self.unity, self.sender]), \
                patch.object(smoke, "wait", side_effect=TimeoutError("discovery")):
            with self.assertRaisesRegex(TimeoutError, "discovery"):
                with smoke.child(["unity"], abort=self.root / "abort"):
                    smoke.send(self.root, "sender", 0, {}, 3000)
        self.sender.terminate.assert_called_once_with()
        self.sender.kill.assert_called_once_with()
        self.assertEqual(self.sender.wait.call_args_list, [call(timeout=5)] * 3)
        self.unity.wait.assert_called_once_with(timeout=5)
        self.unity.terminate.assert_not_called()

    def test_fast_sender_extends_pre_delete_window(self):
        receipt = {"run": "test", "connections": []}
        self.sender.wait.side_effect = [0, 0]
        self.sender.poll.return_value = 0
        with patch.object(smoke.subprocess, "Popen", return_value=self.sender) as launch, \
                patch.object(smoke, "wait", return_value=3210), \
                patch.object(smoke.time, "monotonic", side_effect=[0, .5, 1, 5, 6]):
            smoke.send(self.root, "sender", 0, receipt, 3000)
            smoke.send(self.root, "sender", 1, receipt, 3000)
        self.assertIn("perf frames 10500", launch.call_args.args[0])
        self.sender.terminate.assert_not_called()
        self.sender.kill.assert_not_called()

    def test_offline_launch_after_live_receipt_preserves_failed_trial(self):
        project = self.root / "unity"
        (project / "Assets").mkdir(parents=True)
        (project / "Assets/Room126.unity").write_bytes(b"scene")
        (self.root / "saved.json").write_bytes(b"saved")
        ceiling = self.root / "sender" / smoke.CEILING
        ceiling.parent.mkdir(parents=True)
        ceiling.write_bytes(b"image")
        self.unity.wait.side_effect = [0]
        self.unity.poll.return_value = 0
        offline = Mock(pid=456)
        offline.wait.return_value = 1
        offline.poll.return_value = 1

        def launch(args, **kwargs):
            if "RoomProbe.Run" in args:
                self.assertEqual(kwargs["env"]["ROOM126_PERSIST"], "1")
                return self.unity
            self.unity.wait.assert_called_once_with(timeout=60)
            self.assertEqual(send.call_count, 2)
            self.assertIn("RoomProbe.Reopen", args)
            self.assertIn(project, args)
            self.assertEqual(kwargs["env"]["BLENDITY_PREFS_DIR"], str(self.root / "offline-prefs"))
            self.assertTrue((self.root / "receipt.json").is_file())
            return offline

        with patch.object(smoke, "prepare", return_value={}), patch.object(smoke, "hashes", return_value={}), \
                patch.object(smoke, "fixture"), patch.object(smoke, "captures", return_value={}), \
                patch.object(smoke, "wait"), patch.object(smoke, "send") as send, \
                patch.object(smoke.subprocess, "Popen", side_effect=launch) as popen:
            with self.assertRaisesRegex(ValueError, "offline receiver failed"):
                smoke.run(self.root, Path(smoke.__file__), Path(smoke.__file__), 3000, persist=True)
        self.assertEqual(popen.call_count, 2)
        self.assertTrue(smoke.read(self.root / "receipt.json")["persist"])
        self.assertFalse((self.root / "offline-receipt.json").exists())
