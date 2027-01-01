# SPDX-License-Identifier: GPL-2.0-or-later
import importlib.util
from pathlib import Path
import tempfile
import unittest

script = Path(__file__).resolve().parents[1] / "qualify_unreal.py"
spec = importlib.util.spec_from_file_location("qualify_unreal", script)
suite = importlib.util.module_from_spec(spec)
spec.loader.exec_module(suite)


class Qualification(unittest.TestCase):
    def setUp(self):
        self.row = {"fullTestPath": suite.PREFIX + "JoinedReceiver", "state": "Success",
                    "errors": 0, "entries": [{"event": {"message": "/Game/BlendityStage/Bake_123"}}]}

    def test_disposable_project_copies_only_binaries_and_descriptor(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            plugin = root / "built"
            (plugin / "Binaries").mkdir(parents=True)
            (plugin / "BlendityLiveLink.uplugin").touch()
            (plugin / "Saved").mkdir()
            (plugin / "Saved/BlendityPair126.txt").touch()
            project = suite.prepare(root / "scratch", plugin)
            self.assertTrue(project.is_file())
            self.assertFalse(list(project.parent.rglob("BlendityPair126.txt")))
            self.assertIn("AutoConnect=False", next(project.parent.rglob("*.ini")).read_text())

    def test_skip_and_old_receiver_cannot_pass_as_bake_evidence(self):
        suite.verify({"tests": [self.row]}, ("JoinedReceiver",))
        for bad in [[], [self.row, self.row], [dict(self.row, state="Fail")],
                    [dict(self.row, errors=1)], [dict(self.row, entries=[])],
                    [dict(self.row, entries=self.row["entries"] + [{"event": {"message": "Skipped"}}])]]:
            with self.assertRaises(ValueError):
                suite.verify({"tests": bad}, ("JoinedReceiver",))

    def test_missing_native_case_is_not_qualified(self):
        with self.assertRaises(ValueError):
            suite.verify({"tests": [self.row]}, suite.SUITE)
