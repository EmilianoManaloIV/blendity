# SPDX-License-Identifier: GPL-2.0-or-later
import json
from pathlib import Path
import tempfile
import unittest

import check


def put(root, name, text):
    path = root / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")
    return path


class Delivery(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(dir=Path(__file__).parent)
        self.addCleanup(tmp.cleanup)
        root = Path(tmp.name)
        self.app, self.dist, self.source = root / "運用", root / "dist", root / "source"
        self.setup = put(root, "old.exe", "setup")
        self.link = put(root, "Blendity.lnk", "shortcut")
        self.baseline = root / "before.json"
        self.inputs = self.app, self.setup, self.link
        put(self.source, "VERSION", "1.2.5")
        for src, dst in [("LICENSE", "LICENSE"), ("licenses/a", "licenses/a"),
                         ("docs/MANUAL.md", "docs/MANUAL.md"),
                         ("build/icons/blendity.ico", "blendity.ico"),
                         ("tests/fixtures/livelink_stream.bin", check.inventory.UNREAL_REPLAY)]:
            put(self.source, src, src)
            put(self.app, dst, src)
        for tree in (self.app, self.dist):
            put(tree, "Blendity.exe", "lite")
        put(self.app, "unins000.exe", "uninstaller")
        self.generated = put(self.app, "unins000.dat", "old")
        self.descriptors("1.2.5")

    def descriptors(self, version, unity="com.blendity.livelink"):
        for tree in (self.source, self.app):
            put(tree, "bridges/unity/com.blendity.livelink/package.json",
                json.dumps({"name": unity, "version": version}))
            put(tree, "bridges/unreal/BlendityLiveLink/BlendityLiveLink.uplugin",
                json.dumps({"VersionName": version, "Modules": [
                    {"Name": "BlendityLiveLink", "Type": "Editor"}]}))
            put(tree, "bridges/godot/addons/blendity_livelink/plugin.cfg",
                f'[plugin]\nname="Blendity Live Link"\nscript="plugin.gd"\nversion="{version}"')
            put(tree, "bridges/blender/blendity_livelink/blender_manifest.toml",
                f'id="blendity_livelink"\nversion="{version}"')

    def candidate(self, kind="lite"):
        return check.payload(self.dist, self.app, self.source, kind)

    def test_full_requires_runtime_dependencies(self):
        for tree in (self.app, self.dist):
            for name in ["Blendity-full.exe", "shaders/view.spv", *check.FULL]:
                put(tree, name, name)
        self.assertEqual(self.candidate("full")["status"], "match")
        (self.dist / "datachannel.dll").unlink()
        with self.assertRaises(FileNotFoundError):
            self.candidate("full")

    def test_lite_detects_partial_upgrade(self):
        self.assertEqual(self.candidate()["status"], "match")
        put(self.app, "shaders/old.bin", "preserve")
        put(self.app, "Blendity.exe", "wrong")
        (self.app / check.inventory.UNREAL_REPLAY).unlink()
        report = self.candidate()
        self.assertEqual(report["status"], "fail")
        self.assertEqual(report["extra"], ["shaders/old.bin"])
        self.assertEqual(report["changed"], ["Blendity.exe"])
        self.assertEqual(report["missing"], [check.inventory.UNREAL_REPLAY])

    def test_shared_descriptor_errors(self):
        for version, name in [("1.2.4", "com.blendity.livelink"), ("1.2.5", "wrong")]:
            self.descriptors(version, name)
            with self.assertRaises(ValueError):
                self.candidate()

    def test_incomplete_uninstaller(self):
        self.generated.unlink()
        with self.assertRaises(ValueError):
            self.candidate()
        (self.app / "unins000.exe").unlink()
        self.descriptors("1.2.4")
        with self.assertRaises(ValueError):
            check.snapshot(*self.inputs)

    def test_upgrade_preserves_unknown_files_and_checks_retirements(self):
        for tree in (self.app, self.dist):
            for name in ["Blendity-full.exe", *check.FULL]:
                put(tree, name, name)
        self.descriptors("1.2.4")
        custom = put(self.app, "custom.dat", "owner")
        old = put(self.app, "obsolete.dll", "old")
        self.baseline.write_text(json.dumps(check.snapshot(*self.inputs)), encoding="utf-8")
        self.descriptors("1.2.5")
        old.unlink()

        def upgrade():
            return check.payload(self.dist, self.app, self.source, "full",
                                 baseline=self.baseline, retired=["obsolete.dll"])

        self.assertEqual(upgrade()["status"], "match")
        self.assertEqual(self.candidate("full")["extra"], ["custom.dat"])
        custom.write_bytes(b"replaced")
        self.assertEqual(upgrade()["changed"], ["custom.dat"])
        custom.unlink()
        self.assertEqual(upgrade()["missing"], ["custom.dat"])

    def test_rollback_includes_generated_and_retained_files(self):
        self.descriptors("1.2.4")
        self.baseline.write_text(json.dumps(check.snapshot(*self.inputs)), encoding="utf-8")
        for path in (self.generated, self.setup, self.link):
            original = path.read_bytes()
            path.write_bytes(b"changed")
            self.assertEqual(check.restore(*self.inputs, self.baseline)["status"], "fail")
            path.write_bytes(original)
        extra = put(self.app, "new.bin", "leftover")
        self.assertEqual(check.restore(*self.inputs, self.baseline)["files"]["extra"], ["new.bin"])
        extra.unlink()
        self.assertEqual(check.restore(*self.inputs, self.baseline)["status"], "match")


if __name__ == "__main__":
    unittest.main()
