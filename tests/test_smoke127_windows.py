# SPDX-License-Identifier: GPL-2.0-or-later
"""Scratch Q7 swaps with real room fixtures. Never execute a distribution here."""
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools/verification"))
import smoke127_windows as smoke
sys.path.pop(0)


class InteractiveLaunch(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix="Q8 windows ")
        self.addCleanup(tmp.cleanup)
        self.folder = Path(tmp.name)
        self.child = Mock(pid=408, returncode=0)
        self.child.poll.return_value = None
        self.enterContext(patch.object(smoke.subprocess, "Popen", return_value=self.child))
        self.windows = self.enterContext(patch.object(smoke, "windows", return_value={20: "Blendity Hub"}))
        self.api = self.enterContext(patch.object(smoke.ctypes, "windll", create=True))

    def run_child(self):
        return smoke.launch(["Blendity.exe"], self.folder, {}, "Blendity Hub")

    def test_matching_window_closed_and_exit_checked(self):
        self.assertEqual(self.run_child(), 408)
        self.windows.assert_called_with(408)
        self.assertEqual(self.api.user32.PostMessageW.call_args.args[0].value, 20)
        self.child.wait.assert_called_once_with(timeout=60)

    def test_wrong_window_times_out_without_killing_process(self):
        self.windows.return_value = {29: "Blendity"}
        with patch.object(smoke.time, "monotonic", side_effect=[0, 91]):
            with self.assertRaises(TimeoutError):
                self.run_child()
        self.child.kill.assert_not_called()
        self.child.wait.assert_called_once()

    def test_zero_exit_without_window_fails(self):
        self.child.poll.return_value = 0
        with self.assertRaisesRegex(RuntimeError, "exited early"):
            self.run_child()
        self.windows.assert_not_called()

    def test_crash_on_close_fails(self):
        self.child.returncode = 3
        with self.assertRaisesRegex(RuntimeError, "exited with 3"):
            self.run_child()


class Smoke(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix="Q8 scratch ")
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        self.target = self.root / "windows"
        self.payload = self.root / "payload"
        self.scratch = self.root / "checks"
        self.target.mkdir()
        self.payload.mkdir()
        self.custom = self.target / "Custom.txt"
        self.custom.write_bytes(b"preserve me")
        (self.target / "Blendity.exe").write_bytes(b"previous")
        self.before = smoke.delivery.inventory(self.target)
        for exe in ("Blendity.exe", "Blendity-full.exe"):
            (self.payload / exe).write_bytes(b"candidate")
        for engine, (name, key) in smoke.DESCRIPTORS.items():
            path = self.payload / name
            path.parent.mkdir(parents=True)
            data = json.dumps({key: "1.2.7"})
            if engine in ("godot", "blender"):
                data = ('[plugin]\n' if engine == "godot" else '') + 'version="1.2.7"'
            path.write_text(data, encoding="utf-8")
        self.enterContext(patch.object(smoke.delivery, "_editor_running", return_value=False))
        self.launch = self.enterContext(patch.object(smoke, "launch", return_value=415))

    def deploy(self):
        self.recovery = smoke.delivery.deploy(self.target, self.payload, self.before,
                                              smoke.delivery.inventory(self.payload), ["Blendity.exe"])
        return smoke.check(self.target, self.recovery, self.scratch)

    def assertRestored(self, report):
        self.assertFalse(report["accepted"])
        self.assertTrue(report["restored"], report)
        self.assertEqual(smoke.delivery.inventory(self.target), self.before)
        self.assertTrue(Path(report["failed_tree"]).is_dir())

    def test_both_editions_open_hub_and_room_in_separate_projects(self):
        with patch.dict(smoke.os.environ, {"BLENDITY_LIVELINK_AUTOSTART": "1"}):
            report = self.deploy()
        self.assertTrue(report["accepted"], report)
        self.assertEqual(report["preserved"], 1)
        self.assertEqual(set(report["bridges"]), {"unity", "unreal", "godot", "blender"})
        self.assertEqual(self.launch.call_count, 4)
        folders = set()
        for index, call in enumerate(self.launch.call_args_list):
            command, folder, env, title = call.args
            folders.add(folder)
            self.assertNotIn("BLENDITY_LIVELINK_AUTOSTART", env)
            for key in ("BLENDITY_PROJECT", "BLENDITY_TRASH", "BLENDITY_PREFS_DIR", "USERPROFILE"):
                self.assertEqual(Path(env[key]).parent, folder)
            project = folder / "project"
            expected = [str(self.target / "Blendity-full.exe")] if index < 2 else [
                str(self.target / "Blendity.exe"), "--no-libs"]
            if index % 2:
                expected += ["--project", str(project), "--scene", str(project / "room.scene")]
                self.assertEqual(title, "Shared Room 1.2.7 - Blendity")
            else:
                self.assertEqual(title, "Blendity Hub")
            self.assertEqual(command, expected)
        self.assertEqual(len(folders), 4)
        self.assertEqual(self.custom.read_bytes(), b"preserve me")
        self.assertIn("input_error", smoke.check(self.target, self.recovery, self.scratch))
        self.assertEqual(self.launch.call_count, 4)

    def test_wrong_bridge_version_stops_before_first_launch(self):
        (self.payload / smoke.DESCRIPTORS["unreal"][0]).write_text('{"VersionName":"1.2.6"}')
        self.assertRestored(self.deploy())
        self.launch.assert_not_called()

    def test_lite_failure_rolls_back_and_rejects_consumed_receipt(self):
        self.launch.side_effect = [1, 2, 3, TimeoutError("no room")]
        report = self.deploy()
        self.assertIn("no room", report["failure"])
        self.assertRestored(report)
        retry = smoke.check(self.target, self.recovery, self.root / "retry")
        self.assertIn("input_error", retry)
        self.assertEqual(self.launch.call_count, 4)

    def test_late_custom_change_is_detected_and_retained(self):
        def edit(*args):
            self.custom.write_bytes(b"changed")
            return 8

        self.launch.side_effect = edit
        report = self.deploy()
        self.assertRestored(report)
        self.assertEqual((Path(report["failed_tree"]) / self.custom.name).read_bytes(), b"changed")

    def test_replaced_lite_is_never_launched_after_full(self):
        def change_lite(*args):
            (self.target / "Blendity.exe").write_bytes(b"changed after Full")
            return 10

        self.launch.side_effect = change_lite
        report = self.deploy()
        self.assertRestored(report)
        commands = [call.args[0][0] for call in self.launch.call_args_list]
        self.assertNotIn(str(self.target / "Blendity.exe"), commands)

    def test_scratch_under_recovery_refused_without_mutation(self):
        self.recovery = smoke.delivery.deploy(self.target, self.payload, self.before,
                                              smoke.delivery.inventory(self.payload), ["Blendity.exe"])
        installed = smoke.delivery.inventory(self.target)
        scratch = self.recovery / "previous" / "logs"
        report = smoke.check(self.target, self.recovery, scratch)
        self.assertIn("input_error", report)
        self.assertFalse(scratch.exists())
        self.launch.assert_not_called()
        smoke.delivery.verify(self.target, installed)
        smoke.delivery.verify(self.recovery / "previous", self.before)

    def test_early_hub_project_creation_fails(self):
        def create(command, folder, env, title):
            (folder / "project/Assets").mkdir()
            return 9

        self.launch.side_effect = create
        self.assertRestored(self.deploy())
        self.assertEqual(self.launch.call_count, 1)

    def test_unverifiable_backup_is_reported_without_false_recovery(self):
        def damage(*args):
            (self.recovery / "previous/Custom.txt").write_bytes(b"bad")
            raise RuntimeError("first failure")

        self.launch.side_effect = damage
        report = self.deploy()
        self.assertFalse(report["accepted"] or report["restored"])
        self.assertIn("first failure", report["failure"])
        self.assertIn("Custom.txt", report["restore_error"])
        self.assertEqual(self.custom.read_bytes(), b"preserve me")


if __name__ == "__main__":
    unittest.main()
