# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU regressions for the disposable volume sender and Unreal tick probe."""

import argparse
import json
import os
from pathlib import Path
import re
import runpy
import shutil
import sys
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, call, patch


VOLUME_TOOLS = Path(__file__).resolve().parents[1] / "tools/ll125/volumes"
sys.path.insert(0, str(VOLUME_TOOLS))
import sandbox


class SenderCaseTest(unittest.TestCase):
    def setUp(self):
        directory = TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name).resolve()
        self.base = self.root / "scratch"
        self.run_root = self.base / "inventory"
        self.run_root.mkdir(parents=True)
        self.names = ("sender", *sandbox.vg.ENGINES)
        self.args = argparse.Namespace(
            base=self.base, revision="a" * 40, dlls=self.base / "dlls",
            **{name: self.base / name for name in self.names},
        )

    def launch_with_mock_peers(self, folder, inspect_sender):
        seen = []

        def launch_peer(command, env, cwd, **kwargs):
            name = command[0].name
            self.assertEqual(cwd, folder)
            for setting in ("PREFS_DIR", "TRASH", "CACHE_DIR", "TEST_DIR", "AI_DIR"):
                key = "BLENDITY_" + setting
                self.assertEqual(env[key], str(folder / "env" / name / key))
            self.assertEqual(str(self.args.dlls) in env["PATH"].split(os.pathsep), name == "sender")
            if name == "sender":
                self.assertEqual(env["BLENDITY_PROJECT"], str(folder.resolve()))
                inspect_sender()
                (folder / "port.txt").write_text("5200")
                (folder / "probe-revision.txt").write_text(self.args.revision)
            else:
                self.assertEqual(env["BLENDITY_PROJECT"], str(folder / "env" / name / "BLENDITY_PROJECT"))
            seen.append(name)
            return Mock(returncode=0, poll=Mock(return_value=0))

        with patch.object(sandbox.subprocess, "Popen", side_effect=launch_peer):
            sandbox.launch(self.args, folder)
        self.assertEqual(seen[0], "sender")
        self.assertCountEqual(seen, self.names)
        self.assertEqual(json.loads((folder / "exit.json").read_text()), dict.fromkeys(self.names, 0))

    def test_fresh_cases_scope_sender_and_publish_distinct_identities_before_launch(self):
        parent_project = self.root / "parent"
        parent_project.mkdir()
        initial_scene = parent_project / "example.scene"
        contents = b"\x00fixture scene\r\n\xfe\xff"
        initial_scene.write_bytes(contents)
        identities = set()

        for case, copied in (("mixed", False), ("copy-a", True), ("copy-b", True)):
            with self.subTest(case=case):
                folder = self.run_root / case
                copied_scene = folder / "input.scene"
                if copied:
                    folder.mkdir()
                    shutil.copyfile(initial_scene, copied_scene)

                def inspect_sender():
                    source_marker = folder / "source.scene.ll125/identity"
                    input_marker = folder / "input.scene.ll125/identity"
                    self.assertFalse((folder / "source.scene").exists())
                    self.assertEqual(copied_scene.exists(), copied)
                    self.assertEqual(input_marker.parent.exists(), copied)
                    for marker in (source_marker, input_marker) if copied else (source_marker,):
                        identity = marker.read_bytes()
                        self.assertIsNotNone(re.fullmatch(rb"[0-9a-f]{32}", identity))
                        self.assertNotIn(identity, identities)
                        identities.add(identity)
                    if copied:
                        self.assertEqual(copied_scene.read_bytes(), contents)

                with patch.dict(os.environ, BLENDITY_PROJECT=str(parent_project)):
                    inherited = dict(os.environ)
                    self.launch_with_mock_peers(folder, inspect_sender)
                    self.assertEqual(dict(os.environ), inherited)
                if copied:
                    self.assertEqual(copied_scene.read_bytes(), contents)

        self.assertEqual(len(identities), 5)
        self.assertEqual(list(parent_project.iterdir()), [initial_scene])
        self.assertEqual(initial_scene.read_bytes(), contents)

    def assert_rejected_before_launch(self, folder):
        with patch.object(sandbox.subprocess, "Popen", side_effect=AssertionError("unexpected launch")) as popen:
            with self.assertRaises(ValueError):
                sandbox.launch(self.args, folder)
        popen.assert_not_called()

    def test_paths_outside_scratch_base_are_rejected_before_writes(self):
        outside = self.root / "outside"
        outside.mkdir()
        scene = outside / "input.scene"
        scene.write_bytes(b"outside")
        for folder in (outside, self.base / ".." / outside.name, self.base):
            with self.subTest(folder=folder):
                self.assert_rejected_before_launch(folder)
        self.assertEqual(list(outside.iterdir()), [scene])
        self.assertEqual(scene.read_bytes(), b"outside")
        self.assertEqual(list(self.base.iterdir()), [self.run_root])

    def test_linked_input_is_rejected_before_writes(self):
        original = self.root / "original.scene"
        original.write_bytes(b"original")
        folder = self.run_root / "linked"
        folder.mkdir()
        linked = folder / "input.scene"
        os.link(original, linked)
        self.assert_rejected_before_launch(folder)
        self.assertEqual(list(folder.iterdir()), [linked])
        self.assertEqual(linked.read_bytes(), b"original")
        self.assertEqual(original.read_bytes(), b"original")

    def test_symbolic_input_is_rejected_before_writes(self):
        original = self.root / "original.scene"
        original.write_bytes(b"original")
        folder = self.run_root / "symlink"
        folder.mkdir()
        linked = folder / "input.scene"
        try:
            linked.symlink_to(original)
        except (NotImplementedError, OSError) as exc:
            self.skipTest(f"Cannot create a file symlink: {exc}")
        self.assert_rejected_before_launch(folder)
        self.assertEqual(list(folder.iterdir()), [linked])
        self.assertEqual(original.read_bytes(), b"original")

    def test_spent_cases_and_preexisting_identity_markers_are_preserved(self):
        for case, sentinel in (
            ("spent", "done.txt"),
            ("old-source", "source.scene.ll125/identity"),
            ("old-copy", "input.scene.ll125/identity"),
        ):
            with self.subTest(case=case):
                folder = self.run_root / case
                existing = folder / sentinel
                existing.parent.mkdir(parents=True)
                existing.write_bytes(b"f" * 32)
                original_paths = set(folder.rglob("*"))
                self.assert_rejected_before_launch(folder)
                self.assertEqual(set(folder.rglob("*")), original_paths)
                self.assertEqual(existing.read_bytes(), b"f" * 32)

    def test_wrong_sender_revision_prevents_receivers_from_launching(self):
        folder = self.run_root / "wrong-revision"
        sender = Mock(returncode=-1, poll=Mock(return_value=None))

        def launch_sender(command, cwd, **kwargs):
            self.assertEqual(command[0], self.args.sender)
            (cwd / "port.txt").write_text("5200")
            (cwd / "probe-revision.txt").write_text("b" * 40)
            return sender

        with patch.object(sandbox.subprocess, "Popen", side_effect=launch_sender) as popen:
            with self.assertRaisesRegex(ValueError, "linked sender"):
                sandbox.launch(self.args, folder)
        popen.assert_called_once()
        sender.kill.assert_called_once()
        sender.wait.assert_called_once()

    def test_sender_early_exit_prevents_receivers_from_launching(self):
        folder = self.run_root / "exited-sender"
        sender = Mock(returncode=7, poll=Mock(return_value=7))
        with patch.object(sandbox.subprocess, "Popen", return_value=sender) as popen:
            with self.assertRaisesRegex(ValueError, "sender startup"):
                sandbox.launch(self.args, folder)
        popen.assert_called_once()
        sender.kill.assert_not_called()
        sender.wait.assert_called_once()


class UnrealTickTest(unittest.TestCase):
    def setUp(self):
        directory = TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name).resolve()
        self.levels = SimpleNamespace(new_level=Mock(return_value=True),
                                      save_current_level=Mock(return_value=True))
        self.world = object()
        editor = SimpleNamespace(get_editor_world=Mock(return_value=self.world))
        level_type = object()
        editor_type = object()
        self.handle = object()
        self.clock = Mock(return_value=0)
        engine = SimpleNamespace(
            LevelEditorSubsystem=level_type, UnrealEditorSubsystem=editor_type,
            get_editor_subsystem={level_type: self.levels, editor_type: editor}.__getitem__,
            SystemLibrary=SimpleNamespace(execute_console_command=Mock()),
            EditorPythonScripting=SimpleNamespace(set_keep_python_script_alive=Mock()),
            register_slate_post_tick_callback=Mock(return_value=self.handle),
            unregister_slate_post_tick_callback=Mock(),
        )
        self.engine = engine
        with patch.dict(os.environ, VG_FOLDER=str(self.root), VG_CASE="mixed"):
            with patch.dict(sys.modules, unreal=engine, time=SimpleNamespace(monotonic=self.clock)):
                runpy.run_path(str(VOLUME_TOOLS / "probes/live.py"))
        engine.register_slate_post_tick_callback.assert_called_once()
        self.tick = engine.register_slate_post_tick_callback.call_args.args[0]

    def assert_released(self):
        self.engine.unregister_slate_post_tick_callback.assert_called_once_with(self.handle)
        self.assertEqual(self.engine.EditorPythonScripting.set_keep_python_script_alive.call_args_list,
                         [call(True), call(False)])

    def test_readiness_and_nested_save_tick_allow_later_observation_and_completion(self):
        self.tick(0.1)
        (self.root / "port.txt").touch()
        request = self.root / "unreal-request"
        request.touch()

        def save_level():
            self.tick(0.1)
            return True

        self.levels.save_current_level.side_effect = save_level
        self.tick(0.1)
        self.levels.save_current_level.assert_called_once()
        observe = self.engine.SystemLibrary.execute_console_command
        observe.assert_called_once_with(self.world, "Blendity.ObserveHub")
        self.assertFalse((self.root / "unreal.failure").exists())
        self.engine.unregister_slate_post_tick_callback.assert_not_called()
        self.engine.EditorPythonScripting.set_keep_python_script_alive.assert_called_once_with(True)

        request.unlink()
        self.tick(0.1)
        self.assertEqual(observe.call_count, 2)
        (self.root / "done.txt").touch()
        self.tick(0.1)
        self.assertTrue((self.root / "unreal.finished").is_file())
        self.assertFalse((self.root / "unreal.failure").exists())
        self.assert_released()

    def test_failed_save_records_failure_and_releases_callback(self):
        (self.root / "port.txt").touch()
        (self.root / "unreal-request").touch()
        self.levels.save_current_level.return_value = False

        self.tick(0.1)

        self.assertIn("RuntimeError: cannot save scratch level",
                      (self.root / "unreal.failure").read_text())
        self.assertFalse((self.root / "unreal.finished").exists())
        self.assert_released()

    def test_timeout_records_failure_and_releases_callback(self):
        self.clock.return_value += 541

        self.tick(0.1)

        self.assertIn("TimeoutError", (self.root / "unreal.failure").read_text())
        self.assertFalse((self.root / "unreal.finished").exists())
        self.assert_released()


if __name__ == "__main__":
    unittest.main()
