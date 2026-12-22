# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline integration tests for packaging/fetch_blender_libs.sh (Git LFS and Bash)."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


PRIMARY = "https://projects.blender.org/blender/blender.git"
MIRROR = "https://github.com/blender/blender.git"
LIB = "https://projects.blender.org/blender/lib-windows_x64.git"
COLOURS = Path("release/datafiles/colormanagement")


class ColourFetch(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.target = self.root / "scratch blender" / COLOURS
        self.env = {k: v for k, v in os.environ.items() if not k.startswith("GIT_")}
        self.env.update(GIT_CONFIG_GLOBAL=str(self.root / "fixture.gitconfig"),
                        GIT_CONFIG_NOSYSTEM="1", GIT_ALLOW_PROTOCOL="file",
                        GIT_TERMINAL_PROMPT="0")
        self.bash = "bash"
        if os.name == "nt":
            self.bash = str(Path(shutil.which("git")).parents[1] / "bin/bash.exe")
        package = self.root / "packaging"
        package.mkdir()
        shutil.copyfile(Path(__file__).resolve().parents[1] / "packaging/fetch_blender_libs.sh",
                        package / "fetch_blender_libs.sh")
        self.repo = self.root / "fixture"
        self.repo.mkdir()
        self.git("init", "-q")
        for url, name in ((LIB, "fixture"), (PRIMARY, "primary"), (MIRROR, "mirror")):
            self.git("config", "--global", "url." + (self.root / name).as_uri() + ".insteadOf", url)
        data = self.repo / COLOURS
        data.mkdir(parents=True)
        (data / "lut").write_text("lookup")
        self.missing = self.commit()
        (data / "config.ocio").write_text("pinned")
        self.pin = self.commit()
        (data / "config.ocio").write_text("newer")
        self.tip = self.commit()

    def git(self, *args):
        return subprocess.check_output(["git", *args], cwd=self.repo, env=self.env, text=True).strip()

    def commit(self):
        self.git("add", ".")
        self.git("-c", "user.name=fixture", "-c", "user.email=test@example.invalid",
                 "commit", "-qm", "fixture")
        return self.git("rev-parse", "HEAD")

    def enable(self, name):
        self.git("clone", "-q", "--bare", ".", str(self.root / name))

    def fetch(self, success=True, pin=None):
        (self.root / "packaging/blender-libs.txt").write_bytes(
            f"windows_x64 {self.tip}\nblender {pin or self.pin}\n".encode())
        result = subprocess.run([self.bash, "packaging/fetch_blender_libs.sh",
                                 "windows_x64", "scratch blender"], cwd=self.root,
                                env=self.env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                text=True, timeout=60)
        self.assertEqual(result.returncode == 0, success, result.stdout)
        self.assertFalse(list(self.target.parent.glob(".colour-fetch.*")))
        if success:
            self.assertEqual((self.target / "config.ocio").read_text(), "pinned")
            self.assertEqual((self.target / "lut").read_text(), "lookup")
        else:
            self.assertFalse((self.target / "config.ocio").exists())
        return result.stdout

    def test_primary_and_warm_config(self):
        self.enable("primary")
        log = self.fetch()
        self.assertIn(PRIMARY, log)
        self.assertNotIn(MIRROR, log)
        log = self.fetch()
        self.assertNotIn(PRIMARY, log)
        self.assertNotIn(MIRROR, log)

    def test_failure_then_mirror_then_primary(self):
        old = self.root / "build/blender-datafiles"
        self.git("init", "-q", str(old))
        self.git("-C", str(old), "remote", "add", "origin", "unchanged")
        log = self.fetch(False)
        self.assertLess(log.index(PRIMARY), log.index(MIRROR))
        self.assertFalse(self.target.exists())
        self.enable("mirror")
        log = self.fetch()
        self.assertLess(log.index(PRIMARY), log.index(MIRROR))
        self.assertEqual(self.git("-C", str(old), "config", "remote.origin.url"), "unchanged")
        self.enable("primary")
        self.target.rename(self.root / "previous colours")
        self.assertNotIn(MIRROR, self.fetch())

    def test_mirror_skips_unavailable_font_but_requires_colour_lfs(self):
        # Both entries are real LFS pointers. Only the nested LUT has a payload.
        mirror = self.root / "mirror"
        self.git("config", "--global", "lfs.url", mirror.as_uri())
        (self.repo / ".gitattributes").write_text("*.bz2 filter=lfs -text\n*.cube filter=lfs -text\n")
        (self.repo / COLOURS / "config.ocio").write_text("pinned")

        def pointer(path, payload):
            oid = hashlib.sha256(payload).hexdigest()
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(("version https://git-lfs.github.com/spec/v1\n"
                              f"oid sha256:{oid}\nsize {len(payload)}\n").encode())
            return mirror / "lfs/objects" / oid[:2] / oid[2:4] / oid

        pointer(self.repo / COLOURS.parent / "DejaVuSans-Lite.sfd.bz2", b"font")
        payload = b"required colour data"
        lut = Path("luts/fixture.cube")
        obj = pointer(self.repo / COLOURS / lut, payload)
        pin = self.commit()
        self.enable("mirror")
        obj.parent.mkdir(parents=True, exist_ok=True)
        obj.write_bytes(payload)
        log = self.fetch(pin=pin)
        self.assertIn(MIRROR, log)
        self.assertEqual((self.target / lut).read_bytes(), payload)

        self.target.rename(self.root / "previous colours")
        obj.unlink()
        self.assertIn("fixture.cube", self.fetch(False, pin))
        self.assertFalse(self.target.exists())

    def test_mirror_missing_config(self):
        self.enable("mirror")
        self.assertIn("missing config.ocio", self.fetch(False, self.missing))

    def test_config_directory_is_not_a_file(self):
        config = self.repo / COLOURS / "config.ocio"
        config.unlink()
        config.mkdir()
        (config / "placeholder").write_text("invalid")
        invalid = self.commit()
        self.enable("mirror")
        self.assertIn("missing config.ocio", self.fetch(False, invalid))

    def test_mirror_checkout_must_match_pin(self):
        # An annotated tag object fetches successfully but peels to a different HEAD.
        self.git("-c", "user.name=fixture", "-c", "user.email=test@example.invalid",
                 "tag", "-am", "fixture", "tagged", self.pin)
        self.enable("mirror")
        self.assertIn("unexpected Blender HEAD " + self.pin,
                      self.fetch(False, self.git("rev-parse", "tagged")))

    def test_existing_partial_folder_is_preserved(self):
        self.enable("primary")
        self.target.mkdir(parents=True)
        (self.target / "local").write_text("keep")
        self.assertIn("refusing to replace", self.fetch(False))
        self.assertEqual((self.target / "local").read_text(), "keep")


if __name__ == "__main__":
    unittest.main()
