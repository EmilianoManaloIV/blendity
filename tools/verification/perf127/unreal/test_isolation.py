# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline isolation failures and recovery accounting. No Unreal process or trial data."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import Mock

import native127_unreal as adapter


class Isolation(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        self.cache = self.root / "recovery"
        self.cache.mkdir()
        self.env = {}
        for key, name in (("APPDATA", "Roaming"), ("LOCALAPPDATA", "Local")):
            folder = self.root / "profile/AppData" / name
            folder.mkdir(parents=True)
            self.env[key] = str(folder)
        self.pair = "/".join(c * 32 for c in "abc")
        self.folder = self.cache / "Blendity126" / self.pair
        self.row = dict(graph="BlendityMeasure", cache_root=str(self.cache),
                        saved=str(self.root / "Unreal/User/Saved"),
                        roaming=str(self.root / "Unreal/Profile/AppData/Roaming"),
                        local=str(self.root / "Unreal/Profile/AppData/Local"),
                        state_bytes=3, catalog_bytes=4)
        self.obj = adapter.receiver(self.root, "baseline", {"path": "unused"}, "offline", self.env)
        self.obj.process = Mock(pid=123)
        self.obj.process.poll.return_value = None

    def test_redirect_both_directories_and_refuse_warm_root(self):
        adapter.cold_profile(self.root, self.env)
        for key in self.env:
            with self.assertRaises(ValueError):
                adapter.cold_profile(self.root, dict(self.env, **{key: str(self.root)}))
        (self.cache / "old").touch()
        with self.assertRaises(ValueError):
            adapter.cold_profile(self.root, self.env)

    def test_inventory_requires_both_files_and_matches_logical_bytes(self):
        self.obj.stage = 1
        self.obj.pair_code = self.pair
        self.obj.inventory_row = self.row
        with self.assertRaises(ValueError):
            self.obj.recovery_observation()
        self.folder.mkdir(parents=True)
        (self.folder / "live.txt").write_bytes(b"abc")
        with self.assertRaises(ValueError):
            self.obj.recovery_observation()
        (self.folder / "catalog126.bin").write_bytes(b"abcd")
        observation = self.obj.recovery_observation()
        self.assertEqual(observation["disk_cache_bytes"], 7)
        self.assertEqual(observation["cache_root"], str(self.cache))
        self.assertNotIn(self.pair, str(observation))
        self.obj.stage = 2
        with self.assertRaises(ValueError):
            self.obj.recovery_observation()

    def test_fallback_paths_drift_and_pending_files_are_rejected(self):
        self.folder.mkdir(parents=True)
        (self.folder / "live.txt").write_bytes(b"abc")
        (self.folder / "catalog126.bin").write_bytes(b"abcd")
        for key in self.row:
            with self.subTest(key=key), self.assertRaises(ValueError):
                adapter.backing_store(self.root, self.pair, dict(self.row, **{key: "wrong"}))
        (self.folder / "live.txt.pending").touch()
        with self.assertRaises(ValueError):
            adapter.backing_store(self.root, self.pair, self.row)

    def test_no_linked_cache_files(self):
        self.folder.mkdir(parents=True)
        (self.folder / "live.txt").write_bytes(b"abc")
        (self.root / "other").write_bytes(b"abcd")
        os.link(self.root / "other", self.folder / "catalog126.bin")
        with self.assertRaises(ValueError):
            adapter.backing_store(self.root, self.pair, self.row)

    def test_expired_slot_still_requests_cooperative_exit_and_waits(self):
        self.obj.raw.mkdir()
        self.env["BLENDITY_MEASURE_DEADLINE_NS"] = "0"
        self.obj.process.wait.return_value = 0
        self.obj.__exit__(None, None, None)
        self.obj.process.wait.assert_called_once_with(timeout=30)
        self.assertTrue((self.obj.raw / "close").exists())

    def test_timeout_preserves_input_error_and_reports_pid(self):
        self.obj.raw.mkdir()
        self.obj.process.wait.side_effect = subprocess.TimeoutExpired("scratch", 30)
        error = RuntimeError("input failed")
        self.obj.__exit__(RuntimeError, error, None)
        self.assertTrue(any("123 still running" in note for note in error.__notes__))
        self.assertEqual(str(error), "input failed")
        self.obj.process.kill.assert_not_called()
