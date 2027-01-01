# SPDX-License-Identifier: GPL-2.0-or-later
"""Run with py -B tests/test_deploy127_windows.py."""
import hashlib
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools/verification"))
import deploy127_windows as update


class Distribution(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        self.target = self.root / "windows"
        self.package = self.root / "verified"
        for folder in (self.target, self.package):
            folder.mkdir()
            (folder / "Blendity.exe").write_text(folder.name)
        (self.package / "Blendity-full.exe").write_bytes(b"full")
        (self.package / "bridges").mkdir()
        (self.package / "bridges/plugin").write_bytes(b"new")
        (self.target / "old.dll").write_bytes(b"old")
        (self.target / "custom").mkdir()
        (self.target / "custom/settings").write_bytes(b"keep")
        (self.target / "empty").mkdir()
        (self.root / "stable").write_bytes(b"untouched")
        self.before = update.inventory(self.target)
        self.payload = update.inventory(self.package)
        self.owned = ["Blendity.exe", "old.dll"]
        self.running = self.enter_patch()

    def enter_patch(self):
        mock = patch.object(update, "_editor_running", return_value=False)
        self.addCleanup(mock.stop)
        return mock.start()

    def deploy(self):
        return update.deploy(self.target, self.package, self.before, self.payload,
                             self.owned, timeout=0)

    def test_update_preserves_custom_and_restores_even_after_failed_launch(self):
        backup = self.deploy()
        self.assertEqual(backup.parent, self.root)
        update.verify(backup / "previous", self.before)
        self.assertTrue((self.target / "empty").is_dir())
        expected = self.payload | {"custom/settings": self.before["custom/settings"]}
        update.verify(self.target, expected)
        self.assertEqual(json.loads((backup / "receipt.json").read_text())["after"], expected)
        (self.target / "Blendity.exe").write_bytes(b"bad")
        failed = update.rollback(self.target, backup)
        self.assertEqual((failed / "Blendity.exe").read_bytes(), b"bad")
        update.verify(self.target, self.before)
        self.assertEqual((self.root / "stable").read_bytes(), b"untouched")

    def test_repeated_update_keeps_older_recovery_and_rejects_out_of_order_restore(self):
        first = self.deploy()
        second = update.deploy(self.target, self.package, update.inventory(self.target),
                               self.payload, self.payload)
        with self.assertRaises(ValueError):
            update.rollback(self.target, first)
        update.verify(first / "previous", self.before)
        update.rollback(self.target, second)
        update.rollback(self.target, first)
        update.verify(self.target, self.before)

    def test_stale_current_or_payload_and_unowned_collision(self):
        for mapping in (self.before, self.payload):
            with patch.dict(mapping, {"Blendity.exe": "stale"}), self.assertRaises(ValueError):
                self.deploy()
        self.owned.clear()
        with self.assertRaisesRegex(ValueError, "unowned"):
            self.deploy()
        update.verify(self.target, self.before)

    def test_missing_variant_unknown_ownership_and_nested_payload_refused(self):
        (self.package / "Blendity-full.exe").unlink()
        self.payload = update.inventory(self.package)
        with self.assertRaisesRegex(ValueError, "Full"):
            self.deploy()
        (self.package / "Blendity-full.exe").write_bytes(b"full")
        self.payload = update.inventory(self.package)
        self.owned.append("absent")
        with self.assertRaisesRegex(ValueError, "Unknown"):
            self.deploy()
        with self.assertRaisesRegex(ValueError, "Separate"):
            update.deploy(self.target, self.target / "custom", self.before, {}, [])
        update.verify(self.target, self.before)

    def test_busy_editor_and_late_write_abort(self):
        self.running.return_value = True
        with self.assertRaises(TimeoutError):
            self.deploy()
        update.verify(self.target, self.before)

        self.running.side_effect = [False, True]
        with self.assertRaisesRegex(RuntimeError, "restarted"):
            self.deploy()
        update.verify(self.target, self.before)

        def change(target):
            (target / "old.dll").write_bytes(b"late")
            return False

        self.running.side_effect = change
        with self.assertRaises(ValueError):
            self.deploy()
        self.assertEqual((self.target / "old.dll").read_bytes(), b"late")

        self.assertEqual(list(self.root.glob(".deploy127-*")), [])

    def test_editor_exits_and_update_completes(self):
        self.running.side_effect = [True, False, False]
        with patch.object(update.time, "sleep"):
            backup = update.deploy(self.target, self.package, self.before, self.payload, self.owned)
        update.verify(backup / "previous", self.before)

    def test_post_swap_corruption_restores_original(self):
        rename = Path.rename

        def corrupt(path, dest):
            result = rename(path, dest)
            if path.name == "stage":
                (dest / "Blendity.exe").write_bytes(b"corrupt")
            return result

        with patch.object(Path, "rename", corrupt), self.assertRaises(ValueError):
            self.deploy()
        update.verify(self.target, self.before)

    def test_second_rename_failure_restores_original(self):
        rename = Path.rename

        def interrupt(path, dest):
            if path.name == "stage":
                raise PermissionError("locked")
            return rename(path, dest)

        with patch.object(Path, "rename", interrupt), self.assertRaises(PermissionError):
            self.deploy()
        update.verify(self.target, self.before)

    def test_corrupt_backup_does_not_displace_candidate(self):
        backup = self.deploy()
        installed = update.inventory(self.target)
        (backup / "previous/old.dll").unlink()
        with self.assertRaises(ValueError):
            update.rollback(self.target, backup)
        update.verify(self.target, installed)

    def test_hard_link_to_unrelated_file_refused_before_swap(self):
        alias = self.target / "custom/shared"
        alias.hardlink_to(self.root / "stable")
        self.before = {
            **self.before, "custom/shared": hashlib.sha256(b"untouched").hexdigest()}
        with self.assertRaises(ValueError):
            self.deploy()
        self.assertTrue(alias.samefile(self.root / "stable"))
        self.assertEqual((self.target / "Blendity.exe").read_bytes(), b"windows")

    def test_rollback_rename_failure_keeps_both_trees_for_retry(self):
        backup = self.deploy()
        current = update.inventory(self.target)
        rename = Path.rename

        def interrupt(path, dest):
            if path == backup / "previous":
                raise PermissionError("previous locked")
            return rename(path, dest)

        with patch.object(Path, "rename", interrupt), self.assertRaises(PermissionError):
            update.rollback(self.target, backup)
        update.verify(self.target, current)
        update.verify(backup / "previous", self.before)
        update.rollback(self.target, backup)
        update.verify(self.target, self.before)

    def test_linked_subtree_refused(self):
        link = self.package / "outside"
        if os.name == "nt":
            import _winapi
            _winapi.CreateJunction(str(self.target), str(link))
        else:
            link.symlink_to(self.target, target_is_directory=True)
        with self.assertRaisesRegex(ValueError, "Linked"):
            self.deploy()
        update.verify(self.target, self.before)


if __name__ == "__main__":
    unittest.main()
