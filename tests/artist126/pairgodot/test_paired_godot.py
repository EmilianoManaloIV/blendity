# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline 1333 receiver checks. No engine, sender, or sockets."""
from datetime import datetime, timedelta, timezone
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch

from tools.artist126.hub.paired.godot import paired_godot as probe


TOKEN = "a" * 32
SCOPE = dict(project="project", branch="branch", scene="scene")
INFO = dict(SCOPE, v=1, run=TOKEN, sender=123, port=12345, mode="protect",
            pair126="project/branch/scene")
LABELS = (
    "protected removal pauses", "protected Restore replay", "protected Unlink replay",
    "explicit retirement preserves edited bytes",
    "a shared native material's texture is excluded from private Recovery",
    "reopen reconciles interrupted rename and restarts retention",
    "newer source Undo restores exact bytes and owner",
    "stage reverse test through explicit native removal",
    "separate confirmation sends one exact current reverse request",
    "undo and keep source revoke the exact outstanding event",
    "reconnect preserves Unlink without reverse traffic",
    "reverse response settles into fresh complete ready",
)


def capture():
    ids = "10 11 12 20 21 22 23 30 40 41".split()
    binding = dict(SCOPE, peer="godot-test", session="paired")
    revision = "18446744073709551615"
    return dict(run=TOKEN, scope=INFO["pair126"], revision=revision, owners=ids, reopened=ids[:],
                sync=dict(binding, t="sync126", mode="protect"),
                inventory=dict(binding, t="inventory126", mode="protect", revision=revision,
                               objects=ids[:], retention_days=7, catalog126=1),
                ready=dict(binding, t="catalog126", action="ready", revision=revision,
                           v=1, destination="godot_" + "b" * 32))


class Trial(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name) / "trial"

    def test_existing_or_nested_projects_are_untouched(self):
        self.root.mkdir()
        with self.assertRaises(FileExistsError):
            probe.prepare(self.root)
        marker = self.root / "project.godot"
        marker.write_text("existing")
        with self.assertRaises(ValueError):
            probe.prepare(self.root / "nested")
        self.assertEqual(list(self.root.iterdir()), [marker])
        self.assertEqual(marker.read_text(), "existing")

    def test_explicit_local_permission_is_required_before_staging(self):
        for grant in (False, "true", {"authorize": True}):
            with self.subTest(grant=grant), self.assertRaisesRegex(ValueError, "authorize"):
                probe.run(self.root, Path(__file__), Path(__file__), grant)
        self.assertFalse(self.root.exists())

    @patch.object(probe.subprocess, "run")
    def test_staged_profiles_and_local_permission_are_isolated(self, process):
        probe.prepare(self.root)
        end = datetime.now(timezone.utc) + timedelta(minutes=5)
        for kind, key, data in (("local", "PAIR_LOCAL", TOKEN), ("live", "PAIR_CONNECT", json.dumps(INFO))):
            project = probe.stage(self.root, kind, TOKEN)
            self.assertTrue((project / probe.ADDON / "link_client.gd").is_file())
            self.assertTrue((project / "profile").is_dir())
            self.assertIn(TOKEN, (project / "project.godot").read_text())
            with patch.dict(os.environ, ROOM126_SLOT_END=end.isoformat(), PAIR_CONNECT="old", PAIR_LOCAL="old"):
                probe.launch(project, Path(__file__), {key: data})
            env = process.call_args.kwargs["env"]
            self.assertEqual({k: env[k] for k in ("PAIR_CONNECT", "PAIR_LOCAL") if k in env}, {key: data})
            for name in ("APPDATA", "LOCALAPPDATA", "HOME", "XDG_DATA_HOME", "XDG_CONFIG_HOME", "XDG_CACHE_HOME"):
                self.assertEqual(env[name], str(project / "profile"))
            with self.assertRaises(FileExistsError):
                probe.stage(self.root, kind, TOKEN)

    def test_only_protect_inventory_and_ready_for_the_same_reload_count(self):
        probe.check_room(INFO, capture())
        # Godot parses JSON numbers as floats, including the integer catalog version.
        parsed = capture()
        parsed["inventory"].update(catalog126=1.0, retention_days=7.0)
        probe.check_room(INFO, parsed)
        for section, key, value in (
                (None, "run", "f" * 32), (None, "scope", "project/other/scene"),
                (None, "reopened", []), (None, "owners", []),
                ("sync", "mode", "mirror"), ("inventory", "objects", ["10"]),
                ("inventory", "catalog126", 1.5), ("inventory", "revision", "1"), ("inventory", "catalog126", True),
                ("ready", "session", "prior"), ("ready", "branch", "other"),
                ("ready", "action", "reverse"), ("ready", "destination", ""),
                ("ready", "revision", "1"), ("ready", "v", True)):
            report = capture()
            (report[section] if section else report)[key] = value
            with self.subTest(section=section, key=key), self.assertRaises(ValueError):
                probe.check_room(INFO, report)

    def logs(self):
        self.root.mkdir()
        lines = ["PASS " + label for label in LABELS] + [f"PASS other {i}" for i in range(110)]
        local = "\n".join(lines + [f"1317 {len(lines)} checks, 0 failures"]) + "\n"
        live = "ROOM1333 " + json.dumps(capture()) + "\n"
        (self.root / "local.log").write_text(local)
        (self.root / "live.log").write_text(live)
        return local, live

    def test_counts_alone_do_not_prove_local_actions(self):
        local, _ = self.logs()
        probe.check_logs(self.root, INFO)
        for label in LABELS:
            (self.root / "local.log").write_text(local.replace("PASS " + label, "PASS unrelated"))
            with self.subTest(label=label), self.assertRaises(ValueError):
                probe.check_logs(self.root, INFO)

    def test_missing_duplicate_or_error_captures_fail(self):
        _, live = self.logs()
        for value in ("", live * 2, live + "SCRIPT ERROR: parse failed", live + "FAIL removal"):
            (self.root / "live.log").write_text(value)
            with self.subTest(value=value[:20]), self.assertRaises(ValueError):
                probe.check_logs(self.root, INFO)

    def test_verify_checks_sender_outcome_and_rejects_changed_files(self):
        self.logs()
        for kind in ("local", "live"):
            probe.stage(self.root, kind, TOKEN)
        sender = self.root / "sender"
        sender.mkdir()
        (sender / "connect.json").write_text(json.dumps(INFO))
        binary = self.root / "sender.bin"
        binary.write_bytes(b"offline")
        checked = dict(INFO, exit=0)
        (sender / "receipt.json").write_text(json.dumps(checked))
        receipt = dict(files=probe.evidence(self.root), run=TOKEN, sender=probe.digest(binary), godot="b" * 64)
        (self.root / "receipt.json").write_text(json.dumps(receipt))
        pairbase = Mock()
        with patch.dict(sys.modules, pairbase=pairbase), patch.object(sys, "path", sys.path.copy()):
            # Per the 1331 contract pairbase itself rejects nonzero exit.
            pairbase.verify.side_effect = ValueError("failed sender")
            with self.assertRaises(ValueError):
                probe.verify(self.root, binary)
            pairbase.verify.assert_called_once_with(sender, binary)
            pairbase.verify.side_effect = None
            pairbase.verify.return_value = dict(checked, run="c" * 32)
            with self.assertRaises(ValueError):
                probe.verify(self.root, binary)
            pairbase.verify.return_value = checked
            probe.verify(self.root, binary)
            (self.root / "live/probe.gd").write_text("edited")
            with self.assertRaises(ValueError):
                probe.verify(self.root, binary)
