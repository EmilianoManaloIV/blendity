# SPDX-License-Identifier: GPL-2.0-or-later
import json
import re
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/verification"))
import baseline127 as baseline


class BaselineTests(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory(dir=ROOT)
        self.addCleanup(work.cleanup)
        self.work = Path(work.name)
        self.pin = json.loads(baseline.PIN.read_text())
        for name in self.pin["executables"]:
            path = self.work / name
            path.write_bytes(name.encode())
            self.pin["executables"][name] = baseline.digest(path)

    def test_repeated_runs_have_independent_projects_and_trash(self):
        manifest = self.work / "test.json"
        manifest.write_text(json.dumps(self.pin))
        with patch.object(baseline, "PIN", manifest):
            first, second = [baseline.freeze(self.work, self.work) for _ in range(2)]
        self.assertFalse((first / "trash").samefile(second / "trash"))
        self.assertEqual(json.loads((first / "baseline.json").read_text()), self.pin)
        for name in self.pin["files"]:
            project, rel = name.split("/", 1)
            source = ROOT / baseline.PROJECTS[project] / rel
            saved = source.read_bytes()
            if source.suffix in {".mat", ".scene", ".json"}:
                for line in (first / name).read_text().splitlines():
                    if "/" in line or "\\" in line:
                        match = re.search(r'"(Assets/room/[^"]+)"', line)
                        self.assertIsNotNone(match, line)
                        self.assertIn(project + "/" + match[1], self.pin["files"])
            self.assertFalse(source.samefile(first / name))
            self.assertFalse((second / name).samefile(first / name))
            (first / name).write_bytes(b"scratch edit")
            self.assertEqual(source.read_bytes(), saved)
        baseline.verify_copy(second, self.pin["files"])
        with self.assertRaises(ValueError):
            baseline.verify_copy(first, self.pin["files"])

    def test_executable_missing_or_changed(self):
        path = self.work / "Blendity-full.exe"
        path.write_bytes(b"new build")
        with self.assertRaisesRegex(ValueError, "Executable changed"):
            baseline.check_inputs(self.work, self.pin)
        path.unlink()
        with self.assertRaises(FileNotFoundError):
            baseline.check_inputs(self.work, self.pin)

    def test_shared_executable_is_rejected_before_hashing(self):
        name = next(iter(self.pin["executables"]))
        (self.work / "other.exe").hardlink_to(self.work / name)
        with patch.object(baseline, "digest", wraps=baseline.digest) as digest:
            with self.assertRaisesRegex(ValueError, "shared"):
                baseline.check_inputs(self.work, self.pin)
            digest.assert_not_called()

    def directory_alias(self, directory):
        alias = self.work / "alias"
        if sys.platform == "win32":
            import _winapi
            _winapi.CreateJunction(str(directory), str(alias))
        else:
            alias.symlink_to(directory, target_is_directory=True)
        return alias

    def test_linked_distribution_is_rejected_even_with_matching_executables(self):
        dist = self.work / "dist"
        dist.mkdir()
        for name in self.pin["executables"]:
            (dist / name).write_bytes((self.work / name).read_bytes())
        alias = self.directory_alias(dist)
        with self.assertRaisesRegex(ValueError, "Linked path"):
            baseline.check_inputs(alias, self.pin)

    def test_linked_scratch_parent_does_not_redirect_writes_into_an_existing_project(self):
        original = self.work / "original"
        original.mkdir()
        scratch = self.directory_alias(original) / "build"
        manifest = self.work / "test.json"
        manifest.write_text(json.dumps(self.pin))
        with patch.object(baseline, "PIN", manifest):
            with self.assertRaisesRegex(ValueError, "Linked path"):
                baseline.freeze(self.work, scratch)
        self.assertFalse((original / "build").exists())

    def test_changed_source_tree_stops_before_creating_a_project(self):
        manifest = self.work / "test.json"
        self.pin["tree"] = "0" * 40
        manifest.write_text(json.dumps(self.pin))
        scratch = self.work / "scratch"
        with patch.object(baseline, "PIN", manifest):
            with self.assertRaisesRegex(ValueError, "source tree"):
                baseline.freeze(self.work, scratch)
        self.assertFalse(scratch.exists())

    def test_missing_scene_pin(self):
        del self.pin["files"]["room/room.scene"]
        with self.assertRaisesRegex(ValueError, "inventory"):
            baseline.check_inputs(self.work, self.pin)

    def test_matching_bytes_on_a_hard_link_are_rejected(self):
        source = self.work / "original"
        source.write_bytes(b"scene")
        (self.work / "copy").hardlink_to(source)
        with self.assertRaisesRegex(ValueError, "shared"):
            baseline.verify_copy(self.work, {"copy": baseline.digest(source)})


if __name__ == "__main__":
    unittest.main()
