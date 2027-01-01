# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline controls. Never launch a native editor or build."""
from argparse import Namespace
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools/verification"))
import native127 as native
from test_budgets127 import fixture


class NativeRegressions(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.editor = self.root / "Engine/Binaries/Win64/UnrealEditor.exe"
        self.editor.parent.mkdir(parents=True)
        self.editor.touch()
        self.runtime = dict(path=str(self.editor), version="test")

    def test_missing_and_ambiguous_installations_never_substitute(self):
        found = {engine: [] for engine in native.ROOMS}
        found["unity"] = [self.runtime]
        result = native.inventory(found)
        self.assertEqual(result["blender"]["runtime"], "missing")
        self.assertEqual(result["unity"]["room"], "unverified")
        self.assertEqual(native.select(found, "unity", "test"), self.runtime)
        with self.assertRaises(ValueError):
            native.select(found, "unity", "other")
        found["unity"].append(self.runtime)
        with self.assertRaises(ValueError):
            native.select(found, "unity", "test")

    def test_room_runs_use_disposable_persistence_and_independent_verification(self):
        for engine in native.ROOMS:
            steps = native.room_commands(engine, self.editor, self.root, Path("sender"))
            self.assertTrue(Path(steps[-1][2]).is_file())
            self.assertEqual([step[3] for step in steps[-2:]], ["run", "verify"])
            for step in steps[-2:]:
                self.assertIn(str(self.root / "room"), step)
                self.assertIn("--persist", step)
                self.assertIn(str(self.editor), step)

    def test_each_receiver_uses_its_own_qualification(self):
        house = self.root / "house"
        house.mkdir()
        for engine, expected in (("unity", "qualify_unity.py"), ("unreal", "qualify_unreal.py"),
                                 ("godot", "qualify_godot.py"), ("blender", "--factory-startup")):
            args = Namespace(engine=engine, house=house, case="qualify")
            steps = native.commands(args, self.editor, self.root / "new")
            self.assertIn(expected, " ".join(steps[-1]))
        with self.assertRaises(ValueError):
            native.qualification(Namespace(engine="unity", house=house), self.editor, house / "bad")

    def test_failed_launch_keeps_new_evidence_and_refuses_reuse(self):
        scratch = self.root / "trial"
        args = Namespace(case="connected", scratch=scratch, tests="tests", sender="sender",
                         engine="unity", execute=False)
        with patch.object(native, "HERE", self.root), patch.object(
                native.subprocess, "run", side_effect=subprocess.CalledProcessError(1, "test")) as call:
            (self.root / "connected_room127.py").touch()
            self.assertEqual(native.run(args, self.runtime)["status"], "planned")
            call.assert_not_called()
            self.assertFalse(scratch.exists())
            args.execute = True
            with self.assertRaises(subprocess.CalledProcessError):
                native.run(args, self.runtime)
            self.assertTrue((scratch / "fixture/room.scene").is_file())
            self.assertFalse((scratch / "completed.json").exists())
            with self.assertRaises(FileExistsError):
                native.run(args, self.runtime)
            call.assert_called_once()

    def test_missing_console_is_explicit_even_when_the_editor_exists(self):
        args = Namespace(engine="godot", case="qualify", scratch=self.root / "new", execute=False)
        with self.assertRaisesRegex(ValueError, "missing console"):
            native.run(args, self.runtime)

    def test_project_and_incomplete_automation_are_rejected(self):
        (self.root / "Assets").mkdir()
        with self.assertRaises(ValueError):
            native.new_root(self.root / "trial")
        directory = self.root / "automation"
        directory.mkdir()
        (directory / "index.json").write_text(json.dumps(dict(tests=[])))
        with self.assertRaisesRegex(ValueError, "missing Unreal"):
            native.verify_unreal(self.root)

    def test_paired_measurements_and_explicit_capability_gaps(self):
        plan, runs = fixture()
        for item in [plan, *runs]:
            item["context"]["engine"] = "unity test"
        result = native.compare("unity", self.runtime, plan, runs, {"jpeg": False})
        self.assertEqual(result["capabilities"]["jpeg"], "unsupported")
        self.assertEqual(result["capabilities"]["atlas"], "unverified")
        self.assertEqual(result["change"]["update_ms"]["p95"], 1)
        for metric in ("meshes", "materials", "textures", "idle_bytes", "cache_growth_bytes"):
            self.assertIn(metric, result["change"])
        with self.assertRaises(ValueError):
            native.compare("godot", self.runtime, plan, runs, {})
        with self.assertRaises(ValueError):
            native.compare("unity", self.runtime, plan, runs[:-1], {})
        with self.assertRaises(ValueError):
            native.capabilities({"atlas": "false"})


    def test_unreal_requires_success_for_every_joined_case(self):
        project = self.root / "temp/BlendityUnreal-offline"
        room = project / "Content/BlendityStage/Room1207.umap"
        room.parent.mkdir(parents=True)
        room.write_bytes(b"offline")
        def success(name):
            messages = [{"event": {"message": "/Game/BlendityStage/Bake_test"}}] if name == "JoinedReceiver" else []
            return dict(fullTestPath="Blendity.LiveLink." + name, state="Success", errors=0, entries=messages)

        for phase, case in (("stage", "Stage1207"), ("reopen", "Reopen1207")):
            (project / phase).mkdir()
            (project / phase / "index.json").write_text(json.dumps(dict(tests=[success(case)])))
        path = project / "workflow/index.json"
        path.parent.mkdir()
        rows = [success(name) for name in ("SharedPreview", "JoinedReceiver", "Lighting.Conversion",
                                          "ProjectSync126", "SceneBridge", "ReferenceInventory")]
        path.write_text(json.dumps(dict(tests=rows)))
        # The former six-case check accepted this incomplete workflow.
        with self.assertRaises(ValueError):
            native.verify_unreal(self.root)
        rows.extend(success(name) for name in ("ManagedSnapshot", "Replay", "Bulk", "SavedPair1423"))
        path.write_text(json.dumps(dict(tests=rows)))
        native.verify_unreal(self.root)
        for phase in ("workflow", "stage", "reopen"):
            report = project / phase / "index.json"
            original = report.read_bytes()
            report.unlink()
            with self.subTest(phase=phase), self.assertRaises(ValueError):
                native.verify_unreal(self.root)
            report.write_bytes(original)
        room.write_bytes(b"")
        with self.assertRaisesRegex(ValueError, "saved UV"):
            native.verify_unreal(self.root)
        room.write_bytes(b"offline")
        for row in rows:
            with self.subTest(name=row["fullTestPath"]), self.assertRaises(ValueError):
                path.write_text(json.dumps(dict(tests=[r for r in rows if r != row])))
                native.verify_unreal(self.root)
        rows[-1]["state"] = "Skipped"
        path.write_text(json.dumps(dict(tests=rows)))
        with self.assertRaises(ValueError):
            native.verify_unreal(self.root)

    def test_over_budget_candidate_is_reported_even_with_all_capabilities(self):
        plan, runs = fixture()
        for item in [plan, *runs]:
            item["context"]["engine"] = "unity test"
        runs[-1]["idle_bytes"] = plan["limits"]["idle_bytes"] + 1
        result = native.compare("unity", self.runtime, plan, runs, dict.fromkeys(native.FEATURES, True))
        self.assertEqual([(v["metric"], v["run_id"]) for v in result["violations"]],
                         [("idle_bytes", runs[-1]["run_id"])])


if __name__ == "__main__":
    unittest.main()
