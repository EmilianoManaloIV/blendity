# SPDX-License-Identifier: GPL-2.0-or-later
import hashlib
import json
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


TOOL = Path(__file__).with_name("rehearse.py")
DESCRIPTORS = {
    "bridges/unity/com.blendity.livelink/package.json": '{{"version":"{version}"}}',
    "bridges/unreal/BlendityLiveLink/BlendityLiveLink.uplugin": '{{"VersionName":"{version}"}}',
    "bridges/godot/addons/blendity_livelink/plugin.cfg": '[plugin]\nversion="{version}"\n',
    "bridges/blender/blendity_livelink/blender_manifest.toml": 'version="{version}"\n',
}
REPLAY = "bridges/unreal/BlendityLiveLink/Resources/livelink_stream.bin"


def put(root, relative, contents):
    path = root / relative
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(contents, encoding="utf-8")


class RehearsalTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root = Path(tmp.name)
        self.source = root / "source"
        self.dist = root / "dist"
        self.installed = root / "installed"
        self.icons = self.source / "build/icons"

        self.program = {
            "Blendity.exe": "fallback executable",
            "licenses/bundle/bundle-license.txt": "dependency license",
        }
        self.full = {
            "Blendity-full.exe": "full executable",
            "RUNTIME.DLL": "runtime library",
            "datafiles/look/profile.ocio": "display profile",
            "shaders/kernels/default.spv": "shader binary",
        }
        self.packaged = {
            "LICENSE": "application license",
            "licenses/notice.txt": "source license replaces dist copy",
            "docs/MANUAL.md": "manual",
            "bridges/README.md": "Bridge index",
        }
        for relative, contents in (self.program | self.full).items():
            put(self.dist, relative, contents)
        put(self.dist, "licenses/notice.txt", "dist license")
        put(self.dist, "nested/unused.dll", "outside the root wildcard")
        put(self.dist, "blendity_tests.exe", "outside the installer payload")
        for relative, contents in self.packaged.items():
            put(self.source, relative, contents)
        put(self.source, "tests/fixtures/livelink_stream.bin", "replay data")
        put(self.source, REPLAY, "replaced by replay fixture")
        put(self.source, "bridges/blender/__pycache__/cached.pyc", "excluded by Inno")
        put(self.source, "bridges/blender/stray.pyc", "excluded by Inno")
        put(self.icons, "blendity.ico", "installer icon")
        put(self.source, "VERSION", "1.2.4\n")
        self.add_descriptors("1.2.4", self.source)

    def add_descriptors(self, version, root):
        for relative, template in DESCRIPTORS.items():
            put(root, relative, template.format(version=version))

    def fixture_install(self, install_type):
        common = self.program | self.packaged | {
            "blendity.ico": "installer icon", REPLAY: "replay data",
            "unins000.exe": "Inno uninstaller",
            "unins000.dat": "Inno uninstaller data",
            "unins000.msg": "Inno uninstaller messages",
        }
        for relative, contents in (common | (self.full if install_type == "full" else {})).items():
            put(self.installed, relative, contents)
        self.add_descriptors("1.2.4", self.installed)

    def invoke(self, *args, dist=None, source=None, status=0):
        result = subprocess.run(
            [sys.executable, "-B", str(TOOL), str(dist or self.dist), str(self.installed),
             "--source-root", str(source or self.source), *args],
            capture_output=True, text=True, check=False,
        )
        self.assertEqual(result.returncode, status, result.stderr or result.stdout)
        return json.loads(result.stdout) if result.stdout else result.stderr

    def test_full_payload_and_overlays(self):
        self.fixture_install("full")
        report = self.invoke()
        self.assertEqual(report["status"], "match")
        self.assertEqual(report["expected_sha256"], report["installed_sha256"])
        digest = hashlib.sha256(b"source license replaces dist copy").hexdigest()
        self.assertEqual(report["installed_sha256"]["licenses/notice.txt"], digest)
        self.assertEqual(report["version_mismatches"], [])
        self.assertEqual(report["version"], "1.2.4")

    def test_lite_payload_and_stale_full_files(self):
        self.fixture_install("lite")
        self.assertEqual(self.invoke("--type", "lite")["status"], "match")
        for relative, contents in self.full.items():
            put(self.installed, relative, contents)
        self.assertEqual(self.invoke("--type", "lite", status=1)["extra"], sorted(self.full))

    def test_missing_extra_and_changed_files(self):
        self.fixture_install("full")
        (self.installed / "docs/MANUAL.md").unlink()
        put(self.installed, "Blendity.exe", "same-size alteration")
        put(self.installed, "bridges/unins000.dat", "nested uninstall-looking file")
        put(self.installed, "bridges/blender/stray.pyc", "installed cache")
        report = self.invoke(status=1)
        self.assertEqual(report["missing"], ["docs/MANUAL.md"])
        self.assertEqual(report["changed"], ["Blendity.exe"])
        self.assertEqual(report["extra"], ["bridges/blender/stray.pyc", "bridges/unins000.dat"])

    def test_all_four_descriptors_checked_even_when_files_match(self):
        self.fixture_install("full")
        self.add_descriptors("1.2.1", self.source)
        self.add_descriptors("1.2.1", self.installed)
        report = self.invoke(status=1)
        self.assertEqual(report["changed"], [])
        self.assertEqual(set(report["version_mismatches"]), {
            f"{tree}/{bridge}" for tree in ("source", "installed")
            for bridge in ("unity", "unreal", "godot", "blender")
        })

    def test_malformed_installed_descriptor_has_diagnostic(self):
        self.fixture_install("full")
        path = "bridges/unity/com.blendity.livelink/package.json"
        put(self.installed, path, "invalid json")
        report = self.invoke(status=1)
        self.assertEqual(report["changed"], [path])
        self.assertEqual(report["version_mismatches"], ["installed/unity"])
        self.assertIn("error", report["bridge_versions"]["installed"]["unity"])

    def test_missing_full_source_and_identical_roots_are_rejected(self):
        self.fixture_install("lite")
        (self.dist / "Blendity-full.exe").unlink()
        self.assertIn("Blendity-full.exe", self.invoke(status=1))
        self.assertIn("separate distribution", self.invoke(dist=self.installed, status=1))

    def test_rollback_uses_retained_release_inputs_and_historical_bridge_version(self):
        self.fixture_install("full")
        prior_source = self.source.with_name("prior-source")
        prior_dist = self.dist.with_name("prior-dist")
        backup = self.installed.with_name("backup")
        shutil.copytree(self.source, prior_source)
        shutil.copytree(self.dist, prior_dist)
        shutil.copytree(self.installed, backup)
        put(prior_source, "VERSION", "1.2.3\n")
        put(prior_dist, "Blendity.exe", "previous release")
        put(backup, "Blendity.exe", "previous release")
        self.add_descriptors("1.2.1", prior_source)
        self.add_descriptors("1.2.1", backup)
        self.assertIn("requires the Blendity 1.2.3 sources", self.invoke("--rollback", status=1))
        self.assertIn("Blendity.exe", self.invoke(
            "--rollback", dist=prior_dist, source=prior_source, status=1)["changed"])
        shutil.copytree(backup, self.installed, dirs_exist_ok=True)
        report = self.invoke("--rollback", dist=prior_dist, source=prior_source)
        self.assertEqual(report["version"], "1.2.3")
        self.assertEqual(report["expected_bridge_version"], "1.2.1")
        self.assertEqual(len(self.invoke(dist=prior_dist, source=prior_source,
                                         status=1)["version_mismatches"]), 8)


if __name__ == "__main__":
    unittest.main()
