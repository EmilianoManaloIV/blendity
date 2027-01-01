# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline tests of the Unity qualification runner. No Unity launch or project access."""
import json
from pathlib import Path
import tempfile
import unittest
import xml.etree.ElementTree as ET

import qualify_unity as q
import run_replay_tests as replay


class Qualification(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory(dir=Path(__file__).parent)
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        self.project = self.root / "source"
        self.work = self.root / "new"
        for name in ("Assets", "ProjectSettings", "Packages/" + q.PACKAGE):
            (self.project / name).mkdir(parents=True)
        (self.project / "ProjectSettings/ProjectVersion.txt").write_text("m_EditorVersion: 2022.3.22f1")
        self.manifest = self.project / "Packages/manifest.json"
        self.manifest.write_text('{"dependencies":{"sdk":"1.2.3"},"testables":["sdk"]}')

    def test_copy_preserves_original_and_replaces_only_copied_bridge(self):
        before = self.manifest.read_bytes()
        scene = self.project / "Assets/room.unity"
        scene.write_bytes(b"scene")
        copy = q.prepare_copy(self.project, self.work)
        q.configure(copy, self.work / q.PACKAGE)
        self.assertEqual(before, self.manifest.read_bytes())
        self.assertFalse((self.project / ".blendity-smoke-project").exists())
        self.assertFalse((copy / "Packages" / q.PACKAGE).exists())
        self.assertTrue((self.project / "Packages" / q.PACKAGE).is_dir())
        self.assertEqual((copy / "Assets/room.unity").read_bytes(), scene.read_bytes())
        manifest = json.loads((copy / "Packages/manifest.json").read_text())
        self.assertEqual(manifest["dependencies"]["sdk"], "1.2.3")
        self.assertEqual(manifest["testables"], ["sdk", q.PACKAGE])
        self.assertEqual(manifest["dependencies"]["com.unity.test-framework"], "1.1.33")

    def test_overlapping_or_reused_scratch_is_refused(self):
        for work in (self.project, self.project / "sub", self.root):
            with self.assertRaises(ValueError):
                q.prepare_copy(self.project, work)
        self.work.mkdir()
        with self.assertRaises(FileExistsError):
            q.prepare_copy(self.project, self.work)

    def test_external_package_paths_are_refused_before_launch(self):
        for entry in ("file:../source", "file:D:/owner", "file://share/project", "file:..%2fowner"):
            with self.assertRaises(ValueError):
                q.check_packages({"dependencies": {"local": {"version": entry}}}, self.project / "Packages")
        q.check_packages(["file:" + q.PACKAGE], self.project / "Packages")

    def test_requires_each_joined_case_and_valid_totals(self):
        output = self.root / "result.xml"
        self.assertFalse(q.qualified(output))
        names = replay.REQUIRED_CASES | q.REQUIRED
        for missing in [None, *q.REQUIRED]:
            cases = names - {missing}
            count = str(len(cases))
            root = ET.Element("test-run", result="Passed", total=count, passed=count,
                              failed="0", skipped="0", inconclusive="0")
            for name in cases:
                ET.SubElement(root, "test-case", name=name, fullname=replay.FIXTURE + name, result="Passed")
            ET.ElementTree(root).write(output)
            self.assertEqual(missing is None, q.qualified(output))
            root.set("passed", "0")
            ET.ElementTree(root).write(output)
            self.assertFalse(q.qualified(output))


if __name__ == "__main__":
    unittest.main()
