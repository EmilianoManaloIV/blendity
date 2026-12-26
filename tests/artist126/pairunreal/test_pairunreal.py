# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline controls for 1335. Sender and UE outputs here are synthetic."""
from contextlib import contextmanager
import json
import os
from pathlib import Path
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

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

    def report(self):
        return "\n".join([self.token, json.dumps(self.first), "interrupted restore retained",
                          json.dumps(self.second), json.dumps(self.request),
                          json.dumps(self.cancel), "cancelled unlink retained"]) + "\n"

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
    def start(self, folder, exe, frames):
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
        self.assertEqual((self.root / ue.PAIR).read_text(), self.info["pair126"])
        if "-Cold1335" in args:
            self.events.append("cold")
            self.assertFalse(any(str(arg).startswith("-Port1335") for arg in args))
            (self.live / "cold.txt").write_text(self.cold)
        else:
            self.events.append("live")
            self.assertIn("-Port1335=12345", args)
            (self.live / "live-report.txt").write_text(self.report())
            self.catalog.mkdir(parents=True)
            (self.catalog / "catalog126.bin").write_bytes(b"catalog")
            (self.catalog / "live.txt").write_bytes(b"records")
        yield SimpleNamespace(wait=lambda timeout: 0)

    def test_cold_after_exit_and_modification_invalidates_evidence(self):
        sender = SimpleNamespace(start=self.start, check=lambda info: self.events.append("check"),
                                 verify=lambda folder, exe: ue.smoke.read(folder / "receipt.json"))
        with patch.dict(sys.modules, pairbase=sender), patch.object(ue.smoke, "child", self.child), \
                patch.dict(os.environ, ROOM126_SLOT_END="2099-01-01T00:00:00+00:00"):
            ue.run(self.root, self.sender, self.editor, self.token)
            self.assertEqual(self.events, ["start", "live", "check", "exit", "cold"])
            with self.assertRaises(ValueError):
                ue.staged(self.root, self.token)
            for file in (self.sender, self.editor, self.catalog / "catalog126.bin",
                         self.catalog / "live.txt", self.live / "cold.txt",
                         self.live / "live-report.txt", self.live / "approval.txt", self.root / ue.PAIR):
                with self.subTest(file=file):
                    original = file.read_bytes()
                    file.write_bytes(original + b" ")
                    with self.assertRaises(ValueError):
                        ue.verify(self.root, self.sender, self.editor)
                    file.write_bytes(original)
            ue.verify(self.root, self.sender, self.editor)


if __name__ == "__main__":
    unittest.main()
