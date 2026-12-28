# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise real sender arguments and evidence checks without native processes."""
from contextlib import contextmanager
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import Mock, patch

import room126 as probe

smoke = probe.smoke
MARKER = "room.scene.ll125/identity"
TOKEN = b"0123456789abcdef" * 2


class Identity(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        folder = Path(temp.name).resolve()
        self.sender, self.editor = folder / "sender", folder / "editor"
        self.sender.touch()
        self.editor.touch()
        self.root = folder / "trial"
        source = self.root / "source"
        ceiling = source / smoke.CEILING
        ceiling.parent.mkdir(parents=True)
        ceiling.write_bytes(b"texture")
        (source / "room.scene").write_bytes(b"room")
        smoke.publish(self.root / "stage.json", dict(run="test", files=smoke.hashes(self.root)))
        (self.root / "Live").mkdir()
        self.marker = self.root / "sender" / MARKER
        self.commands = []
        self.generated = TOKEN
        self.replacement = None
        self.enterContext(patch.object(smoke, "fixture"))
        self.enterContext(patch.object(smoke, "wait", return_value=12345))
        self.enterContext(patch.object(smoke, "child", self.child))
        self.enterContext(patch.object(probe, "check"))
        self.reopen = self.enterContext(patch.object(probe, "reopen"))

    @contextmanager
    def child(self, args, **kwargs):
        if args[0] == self.editor:
            (self.root / "saved.txt").write_text("test")
            for i in range(3):
                smoke.publish(self.root / f"{i}.json", {})
        else:
            self.assertEqual(args[0], self.sender)
            self.assertEqual(kwargs["cwd"], self.root / "sender")
            commands = [args[i+1] for i, flag in enumerate(args) if flag == "--cmd"]
            self.commands.append(commands)
            if "livelink identity enable" in commands and self.generated is not None:
                self.marker.parent.mkdir()
                self.marker.write_bytes(self.generated)
            if len(self.commands) == 2 and self.replacement is not None:
                self.marker.write_bytes(self.replacement)
        process = Mock(pid=1 + len(self.commands))
        process.wait.return_value = 0
        yield process

    def trial(self, persist=True):
        probe.run(self.root, self.sender, self.editor, 10, persist=persist)
        receipt = smoke.read(self.root / "receipt.json")
        opening = ["open " + (self.root / "sender/room.scene").as_posix(), "blockout wait"]
        start = ["livelink start 0"]
        edit = [f"perf frames {receipt['pre_delete_frames']}", "select Staircase", "delete", "blockout wait"]
        enable = ["livelink identity enable"] if persist else []
        self.assertEqual(self.commands, [opening + enable + start, opening + start + edit])
        return receipt

    def test_live_only_keeps_both_commands_unchanged(self):
        self.assertNotIn("identity_sha256", self.trial(False))
        self.assertFalse(self.marker.exists())
        self.reopen.assert_not_called()

    def test_preseeded_source_rejected_before_launch(self):
        marker = self.root / "source" / MARKER
        marker.parent.mkdir()
        marker.write_bytes(TOKEN)
        with self.assertRaises(ValueError):
            self.trial()
        self.assertFalse((self.root / "editor.log").exists())

    def test_missing_first_marker_blocks_reconnect(self):
        self.generated = None
        with self.assertRaises(ValueError):
            self.trial()
        self.assertEqual(len(self.commands), 1)

    def test_reconnect_cannot_replace_identity(self):
        self.replacement = b"a" * 32
        with self.assertRaisesRegex(ValueError, "identity"):
            self.trial()
        self.assertEqual(len(self.commands), 2)
        self.reopen.assert_not_called()

    def replay_rejected(self):
        for persist in (False, True):
            with self.subTest(persist=persist), self.assertRaises(ValueError):
                probe.verify(self.root, self.sender, self.editor, persist=persist)

    def test_first_marker_requires_exact_lowercase_hex(self):
        self.trial()
        info = smoke.read(self.root / "stage.json")
        for token in (TOKEN.upper(), TOKEN[:-1], TOKEN + b"\n", b"g" * 32):
            self.marker.write_bytes(token)
            with self.subTest(token=token), self.assertRaises(ValueError):
                probe.verify_copy(self.root / "sender", info, identity=True)

    def test_replay_checks_marker_even_for_live_portion(self):
        receipt = self.trial()
        self.assertEqual(receipt["identity_sha256"], smoke.digest(self.marker))
        self.reopen.assert_called_once()
        probe.verify(self.root, self.sender, self.editor)
        self.marker.write_bytes(b"f" * 32)
        self.replay_rejected()
        self.marker.write_bytes(TOKEN)
        (self.root / "alias").hardlink_to(self.marker)
        self.replay_rejected()
        self.marker.unlink()
        self.replay_rejected()

    def test_only_generated_identity_allowed_beside_unchanged_room(self):
        self.trial()
        scenes = self.root / "sender/Assets/Scenes"
        scenes.mkdir()
        probe.verify(self.root, self.sender, self.editor)
        for extra in (self.marker.with_name("backup"), self.root / "source/extra", scenes / "extra.scene"):
            extra.touch()
            self.replay_rejected()
            extra.unlink()
        (self.root / "sender/room.scene").write_bytes(b"changed")
        self.replay_rejected()
