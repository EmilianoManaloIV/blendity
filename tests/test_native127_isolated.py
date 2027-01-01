# SPDX-License-Identifier: GPL-2.0-or-later
"""All Windows and process interactions are mocked. No live desktop needed."""
import os
from pathlib import Path
import tempfile
import time
import unittest
from unittest.mock import MagicMock, Mock, patch
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools/verification"))
import native127_adapter as adapter


class Isolation(unittest.TestCase):
    def test_environment_alone_cannot_write_or_start(self):
        with patch.dict(os.environ, BLENDITY_MEASURE_ISOLATED="1"), \
                patch.object(adapter, "windows_state") as probe, \
                patch.object(adapter.sender, "preferences") as prefs, \
                patch.object(adapter, "load_receiver") as load:
            with self.assertRaisesRegex(RuntimeError, "reservation"):
                with adapter.session(Path("."), "baseline", {}, "run", {}):
                    self.fail("entered without trusted reservation")
            probe.assert_not_called()
            prefs.assert_not_called()
            load.assert_not_called()

    def test_reservation_checks_logon_console_policy_and_clean_account(self):
        identity = ("testhost", "account", "profile", 3, "logon")
        state = dict(zip(("hostName", "sid", "profile", "session", "logon"), identity))
        state.update(console=3, remote=False, interactive=True, noClipboard=True, clean=True, senders=[])
        env = dict(BLENDITY_MEASURE_WINDOWS_PROFILE="profile",
                   BLENDITY_MEASURE_DEADLINE_NS=str(time.monotonic_ns() + 90_000_000_000))
        with patch.object(adapter, "RESERVATIONS", (identity + (time.time()+120,),)), \
                patch.object(adapter, "os", type("Environment", (), dict(name="nt", environ=env))), \
                patch.object(adapter, "windows_state", return_value=state) as probe:
            adapter.preflight()
            for key, value in (("hostName", "other"), ("sid", "other"), ("profile", "other"),
                               ("logon", "next"), ("console", 2), ("remote", True),
                               ("interactive", False), ("noClipboard", False), ("clean", False)):
                probe.return_value = dict(state, **{key: value})
                with self.subTest(key=key), self.assertRaises(RuntimeError):
                    adapter.preflight()
            probe.return_value = state
            env["BLENDITY_MEASURE_DEADLINE_NS"] = str(time.monotonic_ns() + 300_000_000_000)
            with self.assertRaises(RuntimeError):
                adapter.preflight()

    def test_cold_app_directories_and_update_policy(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder).resolve()
            profile = root / "profile"
            env = dict(USERPROFILE=profile, HOME=profile, APPDATA=profile / "AppData/Roaming",
                       LOCALAPPDATA=profile / "AppData/Local")
            for key in ("APPDATA", "LOCALAPPDATA"):
                env[key].mkdir(parents=True)
            adapter.check_profile(root, env)
            with self.assertRaises(ValueError):
                adapter.check_profile(root, dict(env, APPDATA=root))
            (env["LOCALAPPDATA"] / "old").touch()
            with self.assertRaises(ValueError):
                adapter.check_profile(root, env)
            path = root / "prefs_dir/prefs.txt"
            path.parent.mkdir()
            adapter.driver.sender_preferences(path)
            adapter.sender.preferences(root, adapter.driver.ACTIONS)
            self.assertIn("update_check=0", path.read_text().splitlines())


class UnityLaunch(unittest.TestCase):
    """Exercise Q1 launch through Q4 and the actual Unity adapter, stopping at mocked Popen."""

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.editor = self.root / "Blendity.exe"
        self.editor.write_bytes(b"offline editor")
        self.source = self.root / "bridge"
        folder = self.source / "Editor"
        folder.mkdir(parents=True)
        (self.source / "package.json").write_text('{"name":"com.blendity.livelink"}')
        (folder / "LiveLinkClient.cs").write_text("static LiveLinkClient()\n        {\n        }")
        (folder / "LiveLinkRecovery.cs").write_text(
            "Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData)")
        self.child = Mock(pid=77, args=[self.editor])
        self.child.poll.return_value = None
        self.child.wait.return_value = 0
        self.sender = dict(pid=77, session=3, path=str(self.editor))
        self.identity = ("testhost", "account", "profile", 3, "logon")
        self.state = dict(zip(("hostName", "sid", "profile", "session", "logon"), self.identity))
        self.state.update(console=3, remote=False, interactive=True, noClipboard=True, clean=True, senders=[])

    def exercise(self, name, rows, *, handle=77, busy=False, before=False, changed=False):
        env = dict(BLENDITY_MEASURE_ENGINE="unity", BLENDITY_MEASURE_WINDOWS_PROFILE="profile",
                   BLENDITY_MEASURE_DEADLINE_NS=str(time.monotonic_ns()+180_000_000_000),
                   BLENDITY_MEASURE_UNITY_BASELINE=str(self.source),
                   BLENDITY_MEASURE_UNITY_CANDIDATE=str(self.source))
        state = dict(self.state, senders=rows if before else [])
        driver = adapter.driver
        plan = dict(agreement="offline", context={"executable": self.editor.name},
                    builds={"baseline": {"editor_sha256": driver.digest(self.editor)}})
        runtime = dict(path="Unity.exe", version="2022.3.22f1_test")
        launches = []

        def start(argv, **kwargs):
            launches.append(Path(argv[0]).name)
            if argv[0] == "Unity.exe":
                raise RuntimeError("reached mocked Unity launch")
            state.update(senders=rows, clean=not busy)
            if changed:
                self.editor.write_bytes(b"changed editor")
            return self.child

        def observe(row, session, child, cache):
            session.ready(child.pid)
            session.pair()

        with patch.dict(os.environ, env), patch.object(adapter, "os", type("Host", (), dict(name="nt", environ=env))), \
                patch.object(adapter, "RESERVATIONS", (self.identity + (time.time()+300,),)), \
                patch.object(adapter, "windows_state", return_value=state), \
                patch.object(adapter, "handle_pid", return_value=handle), \
                patch.object(adapter.Session, "context", return_value=plan["context"]), \
                patch.object(adapter.sender, "Window") as window, patch.object(adapter, "Relay") as relay, \
                patch.object(driver, "observe", side_effect=observe), \
                patch.object(driver.subprocess, "Popen", side_effect=start):
            window.return_value.pair.return_value = (1234, "project/branch/room")
            relay.return_value.port = 2345
            relay.return_value.traffic.rows = []
            with self.assertRaises(RuntimeError) as error:
                driver.launch(self.root / name, plan, "baseline", 1, self.editor, adapter, runtime)
        return launches, str(error.exception)

    def test_clean_start_then_only_pinned_sender_reaches_unity(self):
        launches, reason = self.exercise("allowed", [self.sender])
        self.assertEqual(launches, ["Blendity.exe", "Unity.exe"])
        self.assertEqual(reason, "reached mocked Unity launch")
        self.child.wait.assert_called_once_with(timeout=30)

    def test_preexisting_sender_still_blocks_all_launches(self):
        launches, _ = self.exercise("foreign", [self.sender], before=True)
        self.assertEqual(launches, [])
        self.assertFalse((self.root / "foreign").exists())

    def test_other_or_substituted_process_cannot_reach_unity(self):
        for name, rows, extra in (
                ("second", [self.sender, dict(self.sender, pid=88)], {}),
                ("missing", [], {}),
                ("wrong-pid", [dict(self.sender, pid=88)], {}),
                ("wrong-path", [dict(self.sender, path="elsewhere/Blendity.exe")], {}),
                ("wrong-session", [dict(self.sender, session=4)], {}),
                ("wrong-handle", [self.sender], dict(handle=88)),
                ("busy", [self.sender], dict(busy=True)),
                ("changed", [self.sender], dict(changed=True))):
            with self.subTest(name=name):
                launches, reason = self.exercise(name, rows, **extra)
                self.assertEqual(launches, ["Blendity.exe"])
                self.assertRegex(reason, "reserved session|unsafe measurement|pinned Q1 child")

    def test_exited_child_cannot_be_replaced_by_same_pid(self):
        self.child.poll.return_value = 0
        launches, _ = self.exercise("reused", [self.sender])
        self.assertEqual(launches, ["Blendity.exe"])



class Cleanup(unittest.TestCase):
    def setUp(self):
        self.window = object.__new__(adapter.sender.Window)
        self.window.pid, self.window.handle = 100, 20
        self.window.deadline = time.monotonic_ns() + 60_000_000_000
        api = self.window.api = Mock()
        api.GetForegroundWindow.return_value = 20
        api.GetWindowThreadProcessId.side_effect = lambda handle, pid: setattr(pid._obj, "value", 100)
        api.GetClassNameW.side_effect = lambda h, buf, n: setattr(buf, "value", "BlendityWindow")
        api.GetWindowTextW.side_effect = lambda h, buf, n: setattr(buf, "value", "room - Blendity")

    def test_expiry_allows_close_but_no_input(self):
        self.window.deadline = 0
        with self.assertRaises(TimeoutError):
            self.window.key("G")
        self.window.close(100)
        self.window.api.PostMessageW.assert_called_once()
        self.assertEqual(self.window.api.PostMessageW.call_args.args[1], 16)

    def test_dirty_focus_loss_requests_close_without_save_keys(self):
        api = self.window.api
        api.GetWindowTextW.side_effect = lambda h, buf, n: setattr(buf, "value", "room* - Blendity")
        api.GetForegroundWindow.return_value = 99
        with self.assertRaisesRegex(RuntimeError, "prompt for PID 100"):
            self.window.close(100)
        api.PostMessageW.assert_called_once()
        self.assertEqual(api.PostMessageW.call_args.args[1], 16)

    def test_unrelated_startup_window_is_never_retained_or_closed(self):
        api = self.window.api
        api.GetWindowThreadProcessId.side_effect = lambda h, pid: setattr(pid._obj, "value", 222)
        with patch.object(time, "monotonic", side_effect=[0, 1, 70]), patch.object(time, "sleep"):
            with self.assertRaises(TimeoutError):
                self.window.ready(100)
        self.assertIsNone(self.window.handle)
        with self.assertRaises(RuntimeError):
            self.window.close(100)
        self.window.handle = 20
        with self.assertRaises(RuntimeError):
            self.window.close(100)
        api.PostMessageW.assert_not_called()

    def test_original_error_survives_all_cleanup_failures_and_reports_receiver_pid(self):
        manager = MagicMock()
        receiver = Mock(spec=["proc"])
        receiver.proc.pid, receiver.proc.poll.return_value = 234, None
        manager.__enter__.return_value = receiver
        manager.__exit__.side_effect = RuntimeError("receiver close")
        original = ValueError("presentation failed")
        with patch.object(adapter, "Session") as session, patch.object(adapter.driver, "save", side_effect=OSError("disk")):
            session.return_value.relay.close.side_effect = TimeoutError("relay")
            with self.assertRaises(ValueError) as caught:
                with adapter.managed_receiver(manager, Path("."), {}, "unity", {}, 0):
                    raise original
        self.assertIs(caught.exception, original)
        for reason in ("relay", "disk", "receiver close", "PID 234"):
            self.assertIn(reason, str(original.__notes__))
        manager.__exit__.assert_called_once()

    def test_cleanup_failure_alone_fails_the_trial(self):
        manager = MagicMock()
        manager.__enter__.return_value = Mock(spec=[])
        manager.__exit__.side_effect = RuntimeError("receiver close")
        with patch.object(adapter, "Session", return_value=Mock(relay=None)):
            with self.assertRaisesRegex(RuntimeError, "receiver close"):
                with adapter.managed_receiver(manager, Path("."), {}, "unity", {}, 0):
                    pass


if __name__ == "__main__":
    unittest.main()
