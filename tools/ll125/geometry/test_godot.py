"""Guard the headless teardown evidence gates without invoking Godot."""
from pathlib import Path
import tempfile
import unittest

import check_godot


class Teardown(unittest.TestCase):
    def test_requires_reference(self):
        with tempfile.TemporaryDirectory() as path:
            with self.assertRaisesRegex(ValueError, "separate"):
                check_godot.verify(Path(path), Path(path))

    def test_leak_warning(self):
        with tempfile.TemporaryDirectory() as path:
            root = Path(path)
            reference = root / "reference"
            reference.mkdir()
            (root / "generated.log").write_text(
                "baseline 0\nedited 0\nreleased panels with 4 materials held\n"
                "WARNING: ObjectDB instances leaked at exit\n", encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "renderer"):
                check_godot.verify(root, reference)
