# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline qualification of local Windows packaging. No compiler, editor or GPU."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools/verification"))
import package127_windows as package
from image_compare import write_png
from vg124.install.rehearse import DESCRIPTORS


class PackageTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.work = Path(scratch.name)
        self.root = self.work / "windows"
        self.pin = "1" * 40

    def payload(self):
        for name in (*package.REQUIRED_FILES, "licenses/libdatachannel/plog.txt",
                     "shaderc_shared.dll", "vcruntime140.dll", "msvcp140.dll"):
            path = self.root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(b"fixture")
        for name, _ in DESCRIPTORS.values():
            shutil.copyfile(package.ROOT / name, self.root / name)
        for exe, flavor in ((package.FULL, "full"), (package.LITE, "lite")):
            (self.root / exe).write_bytes(b"MZ\0" + package.tag(self.pin, flavor) + b"\0" + b"1.2.7\0")
        shader = self.root / "shaders/gpu_kernel_0123456789abcdef.spv"
        shader.parent.mkdir()
        shader.write_bytes(bytes.fromhex("03022307") + bytes(16))
        return shader

    def test_application_and_all_four_packaged_bridges_match(self):
        self.assertEqual((package.ROOT / "VERSION").read_text().strip(), "1.2.7")
        self.payload()
        files = package.verify_payload(self.root, self.pin)
        self.assertIn("docs/MANUAL.md", files)
        name, _ = DESCRIPTORS["unity"]
        path = self.root / name
        path.write_text(path.read_text().replace("1.2.7", "1.2.6"))
        with self.assertRaisesRegex(ValueError, "unity"):
            package.verify_payload(self.root, self.pin)

    def test_missing_runtime_or_corrupt_shader_blocks_delivery(self):
        shader = self.payload()
        shader.write_bytes(b"invalid")
        with self.assertRaisesRegex(ValueError, "SPIR-V"):
            package.verify_payload(self.root, self.pin)
        (self.root / "embree4.dll").unlink()
        with self.assertRaisesRegex(ValueError, "embree4"):
            package.verify_payload(self.root, self.pin)

    def test_wrong_revision_or_full_substituted_for_lite_is_rejected(self):
        self.payload()
        with self.assertRaisesRegex(ValueError, "identity"):
            package.verify_payload(self.root, "2" * 40)
        shutil.copyfile(self.root / package.FULL, self.root / package.LITE)
        with self.assertRaisesRegex(ValueError, "identity"):
            package.verify_payload(self.root, self.pin)

    def test_exact_copy_catches_added_and_changed_files_and_never_overwrites(self):
        source = self.work / "input"
        source.write_bytes(b"original")
        files = package.copy_checked({"docs/manual": source}, self.root)
        extra = self.root / "old.dll"
        extra.write_bytes(b"stale")
        with self.assertRaisesRegex(ValueError, "old.dll"):
            package.check_files(self.root, files)
        extra.unlink()
        (self.root / "docs/manual").write_bytes(b"modified")
        with self.assertRaisesRegex(ValueError, "docs/manual"):
            package.check_files(self.root, files)
        with self.assertRaises(FileExistsError):
            package.copy_checked({"docs/manual": source}, self.root)
        self.assertEqual((self.root / "docs/manual").read_bytes(), b"modified")
        self.assertEqual(source.read_bytes(), b"original")

    def test_native_failure_is_propagated_and_lite_has_no_full_or_owner_paths(self):
        self.payload()
        with patch.dict(os.environ, {"BLENDITY_OUT": "owner", "BLENDITY_PROJECT": "owner",
                                     "SystemRoot": "C:/Windows"}):
            with patch.object(subprocess, "run", side_effect=subprocess.CalledProcessError(1, "exe")) as run:
                with self.assertRaises(subprocess.CalledProcessError):
                    package.launch(self.work / "lite", {package.LITE: self.root / package.LITE}, package.LITE)
        args = run.call_args.args[0]
        self.assertIn("--no-libs", args)
        self.assertFalse(Path(args[0]).with_name(package.FULL).exists())
        env = run.call_args.kwargs["env"]
        self.assertNotIn("BLENDITY_OUT", env)
        for key in ("BLENDITY_PROJECT", "BLENDITY_TRASH", "BLENDITY_PREFS_DIR", "BLENDITY_CACHE_DIR"):
            self.assertTrue(Path(env[key]).is_relative_to(self.work / "lite"))

    def test_a_zero_exit_without_a_frame_is_not_a_launch(self):
        self.payload()
        with patch.dict(os.environ, {"SystemRoot": "C:/Windows"}), patch.object(subprocess, "run"):
            with self.assertRaises(FileNotFoundError):
                package.launch(self.work / "full", {package.FULL: self.root / package.FULL}, package.FULL)


    def test_launch_requires_complete_rgb_scanlines_even_with_valid_chunk_checksums(self):
        self.payload()

        def capture(args, **kwargs):
            shot = Path(args[args.index("--headless-screenshot") + 1])
            write_png(shot, 1024, 768, pixels)

        for exe in (package.LITE, package.FULL):
            with patch.object(subprocess, "run", side_effect=capture):
                pixels = bytes(1024 * 768 * 3)
                files = {exe: self.root / exe}
                receipt = package.launch(self.work / (exe + "-valid"), files, exe)
                self.assertEqual(len(receipt["frame"]), 64)
                pixels = pixels[:-1]
                with self.assertRaisesRegex(ValueError, "filtered PNG rows"):
                    package.launch(self.work / (exe + "-short"), files, exe)

    def test_truncated_png_with_correct_dimensions_is_not_a_launch(self):
        self.payload()
        def write_frame(args, **kwargs):
            # A truncated capture has the expected signature and dimensions but no image data.
            shot = Path(args[args.index("--headless-screenshot") + 1])
            shot.write_bytes(bytes.fromhex("89504e470d0a1a0a 0000000d49484452 0000040000000300 "
                                           "0806000000 00000000 0000000049454e44ae426082"))
        with patch.object(subprocess, "run", side_effect=write_frame), self.assertRaises(ValueError):
            package.launch(self.work / "lite", {package.LITE: self.root / package.LITE}, package.LITE)


if __name__ == "__main__":
    unittest.main()
