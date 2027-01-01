# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline contract tests only. No process, timing or benchmark output."""
import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import native127_unreal as adapter
import stage


class UnrealContract(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        self.dll = self.root / "fixture.dll"
        self.fixture = dict(nonce="fixture", pid=7, dll=str(self.dll), frame=2, revision="9", x=-1.49,
                            meshes=["wall"] * 10, materials=["surface"] * 10, textures=["screen"] * 7)

    def check(self, **overrides):
        return adapter.validate(dict(self.fixture, **overrides), "fixture", 7, self.dll, 1, 1, 8)

    def test_rejects_foreign_stale_and_incomplete_observations(self):
        self.assertEqual(self.check(), 9)
        for change in (dict(pid=8), dict(dll=str(self.root / "other")), dict(nonce="old"),
                       dict(frame=1), dict(frame=True), dict(revision="8"), dict(revision="09"),
                       dict(revision=str(2**64)), dict(x=-1.5), dict(x=float("nan")),
                       dict(meshes=["wall"] * 9), dict(textures=[]), dict(materials=[""] * 10)):
            with self.subTest(change=change), self.assertRaises(ValueError):
                self.check(**change)

    def test_final_inventory_cannot_hide_later_edit(self):
        row = dict(self.fixture, x=-1.5)
        self.assertEqual(adapter.validate(row, "fixture", 7, self.dll, 11, 1, 9), 9)
        with self.assertRaises(ValueError):
            adapter.validate(row, "fixture", 7, self.dll, 11, 1, 8)

    def test_pair_reads_late_environment_and_rejects_expired_slot(self):
        env = {}
        obj = adapter.receiver(self.root, "candidate", {"path": "unused"}, "trial", env)
        env.update(BLENDITY_MEASURE_PAIR="/".join(x * 32 for x in "abc"), BLENDITY_MEASURE_DEADLINE_NS="0")
        with patch.object(adapter.subprocess, "Popen") as start:
            with self.assertRaises(TimeoutError):
                obj.pair(40000)
            with self.assertRaises(ValueError):
                obj.pair(65536)
            start.assert_not_called()

    def test_rejects_unarmed_and_wrong_placement(self):
        obj = adapter.receiver(self.root, "baseline", {"path": "unused"}, "trial", {})
        obj.stage = 1
        for change in (("old", 10, 0, 0, -1.49), ("trial-1", 11, 0, 0, -1.49),
                       ("trial-1", 10, 0, 0, -1.50)):
            with self.assertRaises(ValueError):
                obj.arm(*change)
        with self.assertRaises(ValueError):
            obj.wait_visible("trial-1", 1)
        with self.assertRaises(ValueError):
            obj.bridge_sha256()

    def test_stage_copies_only_and_retains_final_revision_and_render_checks(self):
        repo = Path(os.environ.get("UNREAL_TEST_SOURCE", stage.HERE.parents[3]))
        plugin = repo / "bridges/unreal/BlendityLiveLink"
        original = plugin / "Source/BlendityLiveLink/Private/BlendityProjectSync.cpp"
        before = original.read_bytes()
        root = self.root / "Live"
        stage.stage(plugin, root)
        self.assertEqual(original.read_bytes(), before)
        private = root / stage.MODULE / "Private"
        sync = (private / original.name).read_text()
        self.assertIn("BLENDITY_UE_RECOVERY", sync)
        self.assertIn('Change.op == "final" && Change.id == 10) Link.WallRevision = Change.revision;', sync)
        self.assertLess(sync.rindex("State.commit(Change);"), sync.index("Link.WallRevision ="))
        observer = (private / "WallFrame.inl").read_text()
        for hook in ("OnBackBufferReadyToPresent", "GetLastRenderTimeOnScreen", "VertexPosition",
                     "Presented <= ObservedFrame", "GetModuleFilename"):
            self.assertIn(hook, observer)
        self.assertIn("BlendityMeasure=(Local=(Type=FileSystem", (root / "Config/DefaultEngine.ini").read_text())
        self.assertIn("Sync.Checkpoint", observer)
        self.assertIn("Sync.State.save()", observer)
        self.assertIn("friend struct FWallFrame;", (private / "BlendityProjectSync.h").read_text())
        self.assertEqual(json.loads((root / "FrameProbe.json").read_text())["schema"], 2)
        with self.assertRaises(ValueError):
            stage.stage(plugin, root)

    def test_no_staging_inside_existing_project(self):
        (self.root / "Assets").mkdir()
        with self.assertRaises(ValueError):
            stage.external(self.root / "Live")


if __name__ == "__main__":
    unittest.main()
