# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline checks for the Godot scratch runner. No native process is launched."""
import hashlib
from pathlib import Path
import tempfile
import unittest

import qualify_godot as runner


class Qualification(unittest.TestCase):
    def test_requires_complete_success_evidence(self):
        marker = runner.SUITE["managed_geometry"]
        success = "1501 25 checks, 0 failures"
        runner.validate(0, success, marker)
        for code, log in [(1, success), (0, ""), (0, "1501 0 checks, 0 failures"),
                          (0, "1501 25 checks, 1 failures"), (0, "SCRIPT ERROR: invalid\n" + success),
                          (0, "FAIL local override\n" + success), (0, success + "\nERROR: parse")]:
            with self.subTest(log=log), self.assertRaises(RuntimeError):
                runner.validate(code, log, marker)

    def test_only_expected_corrupt_png_diagnostics_are_accepted(self):
        path = "res://lighting126-123-456/corrupt.png"
        errors = ('ERROR: Condition "!success" is true. Returning: ERR_FILE_CORRUPT\n'
                  f"ERROR: Error loading image: '{path}'.\n"
                  "ERROR: Failed to load image. Error 16\n")
        passed = "PASS unsafe, absent or corrupt fallback preserves the working image: " + path
        log = errors + passed + "\n1209 91 checks, 0 failures\n"
        marker = runner.SUITE["lighting126"]
        runner.validate(0, log, marker)
        for bad in (log.replace(passed, ""), log.replace(path, "other.png", 1),
                    log + "ERROR: unrelated\n", log.replace("Error 16", "Error 17")):
            with self.assertRaises(RuntimeError):
                runner.validate(0, bad, marker)

    def test_fixture_stays_private_and_auto_connect_disabled(self):
        with tempfile.TemporaryDirectory(dir=runner.HERE) as scratch:
            root = Path(scratch)
            project = runner.stage(root)
            config = (project / "project.godot").read_text()
            self.assertIn(root.name, config)
            self.assertNotIn("plugin.cfg", config)
            self.assertTrue((root / "tests/fixtures/livelink_stream.bin").is_file())
            self.assertTrue((project / "ac123.jsonl").is_file())
            self.assertTrue((project / "qualification_test.gd").is_file())
            for name in ("managed_preview", "managed_terminal_replay"):
                self.assertIn(name, runner.SUITE)
                self.assertTrue((project / (name + "_test.gd")).is_file())
                with self.assertRaises(RuntimeError):
                    runner.validate(0, "1501 59 checks, 0 failures", runner.SUITE[name])
            self.assertFalse((project / ".godot").exists())

    def test_stale_reimport_fails_even_if_texture_exists(self):
        with tempfile.TemporaryDirectory(dir=runner.HERE) as scratch:
            project = Path(scratch)
            target = project / ".godot/imported/qualification.png-abc.ctex"
            target.parent.mkdir(parents=True)
            target.write_bytes(b"old")
            (project / "qualification.png.import").write_text(
                'path="res://.godot/imported/qualification.png-abc.ctex"\n')
            image = project / "qualification.png"
            image.write_bytes(b"red")
            digest = hashlib.md5(image.read_bytes()).hexdigest()
            target.with_suffix(".md5").write_text(f'source_md5="{digest}"\n')
            self.assertEqual(runner.check_import(project), hashlib.sha256(b"old").hexdigest())
            image.write_bytes(b"blue")
            with self.assertRaisesRegex(RuntimeError, "Stale"):
                runner.check_import(project)

    def test_atlas_is_reported_as_preview_only(self):
        addon = runner.HERE / "addons/blendity_livelink"
        client = (addon / "link_client.gd").read_text(encoding="utf-8")
        atlas = (addon / "bulk_atlas.gd").read_text(encoding="utf-8")
        self.assertRegex(client, r'elif receipt.feature == "atlas":\s+status = "Atlas preview updated .*Native lighting is unchanged\.')
        # Atomic preview delivery is now negotiated independently of native GI.
        self.assertIn("bake127=1", client)
        self.assertIn('identity != body.bake127', atlas)
        self.assertIn('elif not body.has("bake127") and pages.has(key)', atlas)
        self.assertIn('if result.route != "preview":', atlas)
        self.assertIn('set_meta("blendity_atlas_preview", true)', atlas)
        self.assertIn("if gi.light_data != null:", atlas)

    def test_adapter_dependencies_are_packaged(self):
        addon = runner.HERE / "addons/blendity_livelink"
        for name in ("plugin", "native_references", "project_catalog", "project_display"):
            text = (addon / (name + ".gd")).read_text(encoding="utf-8")
            for line in text.splitlines():
                if 'preload("' in line:
                    self.assertTrue((addon / line.split('"')[1]).is_file(), line)


if __name__ == "__main__":
    unittest.main()
