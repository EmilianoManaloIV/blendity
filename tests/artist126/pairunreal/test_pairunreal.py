# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline controls for 1335. Sender and UE outputs here are synthetic."""
from contextlib import contextmanager
from datetime import datetime, timedelta, timezone
import getpass
import json
import os
from pathlib import Path
import re
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools/artist126/hub/paired/unreal"))
import pairunreal as ue


class Trial(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        base = Path(scratch.name).resolve()
        self.root = base / "trial"
        self.live = self.root / "Live"
        self.sender, self.editor = base / "sender.bin", base / "editor.bin"
        self.sender.write_bytes(b"sender")
        self.editor.write_bytes(b"editor")
        self.token = ue.stage(self.root)
        scope = dict(project="a"*32, branch="b"*32, scene="c"*32)
        self.info = dict(scope, pair126="/".join(scope.values()), mode="protect", sender=42,
                         v=1, run="f"*32, port=12345)
        self.first = dict(scope, t="catalog126", v=1, action="ready", peer="unreal",
                          destination="lobby", session="first", revision="9")
        self.second = dict(self.first, session="second", revision="10")
        self.request = dict(self.second, owner="30", action="reverse", event="1")
        self.cancel = dict(self.request, action="cancel")
        self.cold = self.token + "\nlobby\n10\nunlinked 30 retained 10\n"
        self.catalog = self.live / "Saved/Blendity126" / self.info["pair126"]
        self.events = []
        self.enterContext(patch.dict(os.environ, ROOM126_SLOT_END="2099-01-01T00:00:00+00:00"))

    def report(self):
        return "\n".join([self.token, json.dumps(self.first), "interrupted restore retained",
                          json.dumps(self.second), json.dumps(self.request),
                          json.dumps(self.cancel), "cancelled unlink retained"]) + "\n"

    def probe_body(self, name):
        # The staged C++ hooks can be checked for wiring without launching Unreal.
        staged = (self.root / ue.PRIVATE / "Pair1335.inl").read_text(encoding="utf8")
        method = re.search(r"^    (?:bool|void) " + name + r"\([^\n]*\)\n    \{\n(.*?)^    \}",
                           staged, re.MULTILINE | re.DOTALL)
        self.assertIsNotNone(method, name)
        return method[1]

    def test_staged_probe_checks_events_at_each_recovery_phase(self):
        live = self.probe_body("Exercise")
        ready = "if (!CheckEvent(Catalog, 0)) return false;"
        self.assertLess(live.index(ready), live.index("Epoch = Catalog.epoch"))
        self.assertLess(live.index("Epoch = Catalog.epoch"), live.index("!Restore && !Reverse("))

        reverse = self.probe_body("Reverse")
        protected = reverse.index('Stage = TEXT("protected refusal")')
        confirm = reverse.index('Stage = TEXT("local confirmation")')
        confirmed = reverse.index('Stage = TEXT("confirmed reverse")')
        event = reverse.index("!CheckEvent(Confirmed, 1)")
        cancel = reverse.index("Sync.Revalidate(Link, true)")
        self.assertLess(protected, confirm)
        self.assertLess(confirm, confirmed)
        self.assertLess(confirmed, event)
        self.assertLess(event, cancel)
        self.assertIn("Sync.Checkpoint != Before", reverse[protected:confirm])
        self.assertIn("Sync.Checkpoint != Before", reverse[confirm:confirmed])
        self.assertIn("Sync.Checkpoint != After", reverse[cancel:])
        self.assertIn("if (!CheckEvent(Catalog, 1)) return false;", self.probe_body("Reopen"))

    def test_staged_probe_names_failure_phase_and_catalog_values_without_token(self):
        tick = self.probe_body("Tick")
        self.assertIn('Epoch ? TEXT("replay") : TEXT("initial")', tick)
        self.assertIn("if (!Exercise(Link, *Sync)) return End(false);", tick)
        self.assertIn('Pass = TEXT("cold")', self.probe_body("Reopen"))
        event = self.probe_body("CheckEvent")
        self.assertIn("epoch=%llu event=%llu expected=%llu", event)
        self.assertIn("Pass, Stage, Catalog.epoch, Catalog.event, Expected", event)
        self.assertIn("return Catalog.event == Expected;", event)
        failure = self.probe_body("End").split("if (!Ok)", 1)[1]
        self.assertIn("pass=%s stage=%s", failure)
        self.assertNotRegex(failure, r"\b(?:Run|Approval)\b")
        self.assertNotIn(self.token, event + failure)

    def test_replay_reports_keep_revision_and_event_distinct(self):
        self.first["revision"] = "5"
        ue.reports(self.token, self.info, self.report(), self.cold)
        for row, mutation, error in (
                (self.first, {"event": "1"}, "invalid ready"),
                (self.second, {"event": "1"}, "invalid ready"),
                (self.request, {"event": "0"}, "confirmation or cancellation mismatch"),
                (self.request, {"event": "10"}, "confirmation or cancellation mismatch"),
                (self.cancel, {"event": "0"}, "confirmation or cancellation mismatch"),
                (self.cancel, {"event": "10"}, "confirmation or cancellation mismatch")):
            with self.subTest(mutation=mutation, action=row["action"], revision=row["revision"]), \
                    patch.dict(row, mutation), self.assertRaisesRegex(ValueError, error):
                ue.reports(self.token, self.info, self.report(), self.cold)
        live = self.report().splitlines()
        live[4], live[5] = live[5], live[4]
        with self.assertRaisesRegex(ValueError, "confirmation or cancellation mismatch"):
            ue.reports(self.token, self.info, "\n".join(live), self.cold)

    def test_only_new_disposable_projects(self):
        self.assertEqual(ue.staged(self.root, self.token), self.token)
        self.assertIn(self.token, (self.root / ue.PRIVATE / "Pair1335.inl").read_text())
        with self.assertRaises((FileExistsError, ValueError)):
            ue.stage(self.root)
        with self.assertRaises(ValueError):
            ue.stage(self.live / "nested")
        self.assertFalse((self.live / "nested").exists())
        (self.live / "Content/local.uasset").touch()
        with self.assertRaises(ValueError):
            ue.staged(self.root, self.token)

    def test_refuses_missing_or_wrong_permission_before_sender(self):
        with patch.dict(sys.modules, pairbase=SimpleNamespace()):
            for approval in (None, "", self.token + "1"):
                with self.assertRaises(ValueError):
                    ue.run(self.root, self.sender, self.editor, approval)
        self.assertFalse((self.live / "approval.txt").exists())

    def test_stale_expiry_or_modified_probe_blocks_launch(self):
        expiry = self.live / "Saved/BlendityExpire126.txt"
        expiry.parent.mkdir(exist_ok=True)
        expiry.touch()
        with self.assertRaises(ValueError):
            ue.staged(self.root, self.token)
        expiry.unlink()
        (self.root / ue.PRIVATE / "Pair1335.inl").write_bytes(b"changed")
        with self.assertRaises(ValueError):
            ue.staged(self.root, self.token)

    def test_stale_handshake_blocks_launch(self):
        sender, child = Mock(), Mock()
        with patch.dict(sys.modules, pairbase=sender), patch.object(ue.smoke, "child", child):
            for name in ("ready1335.txt", "ready1335.part", "port1335.txt", "port1335.part"):
                with self.subTest(name=name):
                    marker = self.live / name
                    marker.write_text(self.token)
                    with self.assertRaisesRegex(ValueError, "stale trial"):
                        ue.run(self.root, self.sender, self.editor, self.token)
                    marker.unlink()
        self.assertFalse((self.live / "approval.txt").exists())
        child.assert_not_called()
        sender.start.assert_not_called()

    def test_verification_refuses_nonempty_or_unrelated_content(self):
        content = self.live / "Content"
        developer = content / "Developers" / getpass.getuser()
        allowed = developer / "Collections"
        allowed.mkdir(parents=True)
        (content / "Collections").mkdir()
        for folder in (content / "Assets", developer / "Unexpected", allowed / "Nested",
                       developer.with_name(developer.name + "-other")):
            with self.subTest(folder=folder):
                folder.mkdir()
                with self.assertRaisesRegex(ValueError, "expected blank Lobby"):
                    ue.staged(self.root, after_launch=True)
                folder.rmdir()
        (allowed / "local.uasset").touch()
        with self.assertRaisesRegex(ValueError, "expected blank Lobby"):
            ue.staged(self.root, after_launch=True)

    def test_verification_refuses_linked_content(self):
        directory = self.live / "Content/Collections"
        target = self.root.parent / "outside-content"
        target.mkdir()
        try:
            directory.symlink_to(target, target_is_directory=True)
        except OSError as error:
            if getattr(error, "winerror", None) != 1314:
                raise
            directory.mkdir()
            original = target / "asset"
            original.touch()
            (directory / "asset").hardlink_to(original)
        with self.assertRaisesRegex(ValueError, "linked trial file"):
            ue.staged(self.root, after_launch=True)

    def test_only_scoped_protected_sender(self):
        for changes in (dict(mode="two-way"), dict(scene="d"*32), dict(port=True), dict(port=65536)):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                ue.scope(dict(self.info, **changes))

    def test_requires_fresh_restore_and_matching_reverse_cancel_and_reload(self):
        ue.reports(self.token, self.info, self.report(), self.cold)
        for row, key, bad in [(self.first, "project", "x"*32), (self.first, "revision", "10"),
                              (self.first, "session", "second"), (self.first, "destination", "other"),
                              (self.request, "owner", "10"), (self.cancel, "event", "2"),
                              (self.cancel, "action", "reverse")]:
            with self.subTest(key=key), patch.dict(row, {key: bad}), self.assertRaises(ValueError):
                ue.reports(self.token, self.info, self.report(), self.cold)
        for live, cold in [(self.report().replace("interrupted", "skipped"), self.cold),
                           (self.report(), self.cold.replace("unlinked", "linked")),
                           (self.report(), self.cold.replace("\n10\n", "\n9\n")),
                           (self.report(), "")]:
            with self.assertRaises(ValueError):
                ue.reports(self.token, self.info, live, cold)

    @contextmanager
    def start(self, folder, exe, frames, *, check_peer):
        check_peer()
        self.assertEqual((self.live / "ready1335.txt").read_text(), self.token)
        self.assertEqual(frames, 90000)
        self.events.append("start")
        folder.mkdir()
        ue.smoke.publish(folder / "connect.json", self.info)
        yield self.info
        self.events.append("exit")
        ue.smoke.publish(folder / "receipt.json", dict(self.info, exit=0))

    @contextmanager
    def child(self, args, **kwargs):
        self.assertIn("-Pair1335=" + self.token, args)
        self.assertEqual((self.live / "approval.txt").read_text(), self.token)
        if "-Cold1335" in args:
            self.events.append("cold")
            self.assertFalse(any(str(arg).startswith("-Port1335") for arg in args))
            (self.live / "cold.txt").write_text(self.cold)
        else:
            self.events.append("live")
            self.assertFalse((self.root / ue.PAIR).exists())
            self.assertFalse(any(str(arg).startswith("-Port1335") for arg in args))
            ready = self.live / "ready1335.txt"
            port = self.live / "port1335.txt"

            def poll():
                if not port.exists():
                    return None
                self.assertEqual((self.root / ue.PAIR).read_text(), self.info["pair126"])
                self.assertEqual(port.read_text(), self.token + ":12345")
                return 0

            ready.write_text(self.token)
            (self.live / "live-report.txt").write_text(self.report())
            self.catalog.mkdir(parents=True)
            (self.catalog / "catalog126.bin").write_bytes(b"catalog")
            (self.catalog / "live.txt").write_bytes(b"records")
            yield SimpleNamespace(poll=poll)
            return
        self.assertEqual((self.root / ue.PAIR).read_text(), self.info["pair126"])
        yield SimpleNamespace(wait=lambda timeout: 0)

    @contextmanager
    def simulate(self, child, sender, tick=None):
        elapsed = 0

        def monotonic():
            return elapsed

        def sleep(seconds):
            nonlocal elapsed
            self.assertGreater(seconds, 0)
            elapsed += 100
            if tick is not None:
                tick(elapsed)

        clock = SimpleNamespace(monotonic=monotonic, sleep=sleep)
        with patch.dict(sys.modules, pairbase=sender), patch.object(ue.smoke, "child", child), \
                patch.object(ue, "time", clock):
            yield

    def test_delayed_editor_does_not_spend_sender_frames_before_ready(self):
        ready = self.live / "ready1335.txt"
        pending = ready.with_suffix(".part")

        @contextmanager
        def child(args, **kwargs):
            with self.child(args, **kwargs) as process:
                if "-Cold1335" not in args:
                    ready.unlink()
                    pending.write_text(self.token[:8])
                yield process

        def tick(elapsed):
            self.assertEqual(self.events, ["live"])
            self.assertFalse((self.root / "sender").exists())
            self.assertFalse((self.root / ue.PAIR).exists())
            self.assertFalse((self.live / "port1335.txt").exists())
            if elapsed == 200:
                pending.write_text(self.token)
                pending.rename(ready)

        sender = SimpleNamespace(start=self.start, check=lambda info: self.events.append("check"),
                                 verify=lambda folder, exe: ue.smoke.read(folder / "receipt.json"))
        with self.simulate(child, sender, tick):
            ue.run(self.root, self.sender, self.editor, self.token)
        self.assertEqual(self.events, ["live", "start", "check", "check", "exit", "cold"])

    def refuse_before_pairing(self, poll, error, message, *, marker=None, tick=None):
        editor_closed = Mock()

        @contextmanager
        def child(args, **kwargs):
            self.assertNotIn("-Cold1335", args)
            if marker is not None:
                (self.live / "ready1335.txt").write_text(marker)
            try:
                yield SimpleNamespace(poll=poll)
            finally:
                editor_closed()

        sender = Mock()
        with self.simulate(child, sender, tick), self.assertRaisesRegex(error, message):
            ue.run(self.root, self.sender, self.editor, self.token)
        sender.start.assert_not_called()
        editor_closed.assert_called_once_with()
        self.assertFalse((self.live / "port1335.txt").exists())
        self.assertFalse((self.root / "proof.json").exists())

    def test_wrong_editor_readiness_cannot_start_sender(self):
        self.refuse_before_pairing(lambda: None, ValueError, "wrong editor readiness",
                                   marker="0" * 32)

    def test_editor_exit_before_pairing_fails_without_waiting(self):
        no_wait = Mock(side_effect=AssertionError("waited after editor exited"))
        self.refuse_before_pairing(lambda: 0, ValueError, "editor exited before pairing", tick=no_wait)

    def test_editor_readiness_is_bounded_by_slot(self):
        end = datetime.now(timezone.utc) + timedelta(seconds=30)
        with patch.dict(os.environ, ROOM126_SLOT_END=end.isoformat()):
            poll = Mock(return_value=None)
            self.refuse_before_pairing(poll, TimeoutError, "editor readiness")
        poll.assert_called_once_with()

    def test_sender_exit_during_live_capture_fails_before_cold(self):
        editor_closed = Mock()

        @contextmanager
        def child(args, **kwargs):
            self.assertNotIn("-Cold1335", args)
            (self.live / "ready1335.txt").write_text(self.token)
            try:
                yield SimpleNamespace(poll=lambda: None)
            finally:
                editor_closed()

        def check(info):
            if (self.live / "port1335.txt").exists():
                raise RuntimeError("sender changed or exited before capture")

        sender = SimpleNamespace(start=self.start, check=check)
        no_wait = Mock(side_effect=AssertionError("waited after sender exited"))
        with self.simulate(child, sender, no_wait), self.assertRaisesRegex(RuntimeError, "sender .* exited"):
            ue.run(self.root, self.sender, self.editor, self.token)
        self.assertEqual(self.events, ["start"])
        editor_closed.assert_called_once_with()
        self.assertFalse((self.root / "sender/receipt.json").exists())
        self.assertFalse((self.root / "proof.json").exists())

    def test_native_failure_with_clean_exit_cannot_start_cold_or_write_proof(self):
        @contextmanager
        def child(args, **kwargs):
            self.assertNotIn("-Cold1335", args)
            (self.live / "ready1335.txt").write_text(self.token)
            yield SimpleNamespace(poll=lambda: 0 if (self.live / "port1335.txt").exists() else None)

        sender = SimpleNamespace(start=self.start, check=Mock())
        with self.simulate(child, sender), self.assertRaisesRegex(ValueError, "live editor failed"):
            ue.run(self.root, self.sender, self.editor, self.token)
        self.assertEqual(self.events, ["start"])
        self.assertTrue((self.live / "port1335.txt").is_file())
        self.assertFalse((self.root / "prefs-cold").exists())
        self.assertFalse((self.root / "proof.json").exists())

    def test_cold_after_exit_and_modification_invalidates_evidence(self):
        sender = SimpleNamespace(start=self.start, check=lambda info: self.events.append("check"),
                                 verify=lambda folder, exe: ue.smoke.read(folder / "receipt.json"))
        with self.simulate(self.child, sender):
            ue.run(self.root, self.sender, self.editor, self.token)
            self.assertEqual(self.events, ["live", "start", "check", "check", "exit", "cold"])
            with self.assertRaises(ValueError):
                ue.staged(self.root, self.token)
            for file in (self.live / "ready1335.txt", self.live / "port1335.txt",
                         self.sender, self.editor, self.catalog / "catalog126.bin",
                         self.catalog / "live.txt", self.live / "cold.txt",
                         self.live / "live-report.txt", self.live / "approval.txt", self.root / ue.PAIR):
                with self.subTest(file=file):
                    original = file.read_bytes()
                    file.write_bytes(original + b" ")
                    with self.assertRaises(ValueError):
                        ue.verify(self.root, self.sender, self.editor)
                    file.write_bytes(original)
            content = self.live / "Content"
            (content / "Collections").mkdir()
            (content / "Developers" / getpass.getuser() / "Collections").mkdir(parents=True)
            ue.verify(self.root, self.sender, self.editor)

    def test_editor_folders_cannot_bypass_prelaunch_empty_content(self):
        (self.live / "Content/Collections").mkdir()
        for allow_cache in (False, True):
            with self.subTest(allow_cache=allow_cache), self.assertRaisesRegex(ValueError, "expected blank Lobby"):
                ue.staged(self.root, self.token, after_launch=allow_cache)


if __name__ == "__main__":
    unittest.main()
