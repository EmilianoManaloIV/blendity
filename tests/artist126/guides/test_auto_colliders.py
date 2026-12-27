# SPDX-License-Identifier: GPL-2.0-or-later

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[3]
GUIDE = ROOT / "docs/guides/auto-colliders.md"
MANUAL = ROOT / "docs/MANUAL.md"
EDITOR = ROOT / "src/editor"


def read(path):
    return path.read_text(encoding="utf-8")


def section(text, start, end):
    return text.split(start, 1)[1].split(end, 1)[0]


class AutoColliderGuidance(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.guide = read(GUIDE)
        cls.manual = section(read(MANUAL), "**Keep a doorway open.**", "### Live Link")
        cls.controls = read(EDITOR / "ac123/inspector.cpp")

    def assert_controls(self, text, source, *labels):
        for label in labels:
            self.assertIn(f'"{label}"', source)
            self.assertIn(f"**{label}**", text)

    def check_fit_actions(self, text):
        self.assertNotIn("Auto Fit Unassigned", text)
        self.assertIn("**Inspector > Add Component > Auto Colliders**", text)
        self.assertRegex(text, r"outside Play and Edit Mode")
        self.assertRegex(text, r"Auto Fit Collision[^.]*immediately")
        self.assertRegex(text, r"Preview Selected Objects.*ready rows.*Apply Checked Objects.*Cancel Batch")

    def test_hidden_setup_single_fit_and_checked_batch(self):
        panels = read(EDITOR / "panels.cpp")
        for label in ("Add Component", "Auto Colliders"):
            self.assertIn(f'"{label}"', panels)
        for text in (self.guide, self.manual):
            self.check_fit_actions(text)
            self.assert_controls(text, read(EDITOR / "world_kit.cpp"), "Auto Fit Collision")
            self.assert_controls(text, self.controls, "Preview Selected Objects", "Apply Checked Objects",
                                 "Cancel Batch", "Collision only")
            self.assertNotIn("**Collision**", text)

    def check_refit(self, text):
        self.assertRegex(text, r"fresh mesh.*Automatic refit preview.*pending")
        self.assertRegex(text, r"Basic fit.*Preview Colliders.*saved compound.*Advanced Preview.*Collision updates")
        self.assertRegex(text, r"Manual.*Regenerate[\s\S]*Apply Pending Parts")

    def test_pending_preview_and_saved_compound_have_distinct_controls(self):
        for text in (section(self.guide, "## Refit after editing", "## Fit a group"), self.manual):
            self.check_refit(text)
            self.assert_controls(text, self.controls, "Automatic refit preview", "Collision updates",
                                 "Adaptive", "Continuous", "Manual", "Regenerate", "Apply Pending Parts")

    def check_stairs(self, text):
        self.assert_controls(text, self.controls, "Stair shape", "Automatic", "Ramp", "Individual Steps",
                             "Hybrid", "Mesh", "Use Mesh Collider")
        self.assertRegex(text, r"Hybrid.*shared shape.*separate filters")
        mesh = text.split("**Mesh**", 1)[1].split("\n\n", 1)[0]
        # The guide starts a new sentence for the skip instruction, unlike the manual.
        self.assertRegex(mesh, r"static.*Use Mesh Collider.*[Ss]kip the (compound )?preview")
        self.assertNotIn("Generate Preview", mesh)

    def test_stairs_mesh_applies_directly(self):
        landing = section(self.guide, "## Check the landing", "## Check the result")
        for text in (landing, self.manual):
            self.check_stairs(text)
        self.assertRegex(landing, r"other choices.*Generate Preview")

    def test_examples_links_and_learn_path(self):
        for text in (self.guide, self.manual):
            for command in ("create Cube", "position 10 0 0", "7 0 0", "13 0 0"):
                self.assertIn(f"`{command}`", text)
            self.assert_controls(text, self.controls, "Check Supported Segment", "Route clearance")
        for command in ("blockout add door", "blockout add stairs l 1 3 2 8"):
            self.assertIn(f"{command}\nblockout bake", self.guide)
        self.assertIn("](guides/auto-colliders.md)", self.manual)
        self.assertIn("](collider-transfer.md)", self.guide)
        self.assertTrue((GUIDE.parent / "collider-transfer.md").is_file())
        self.assertIn("](#repair-a-fit)", self.guide)
        self.assertIn("\n## Repair a fit\n", self.guide)
        self.assertIn("**Modifiers vs Components > Keep a doorway open**", self.manual)
        lesson = section(read(EDITOR / "lessons.cpp"), '{"Modifiers vs Components",', ')"')
        self.assertIn("\n# Keep a doorway open\n", lesson)

    def test_stale_instructions_are_rejected(self):
        for check, old, stale in (
            (self.check_fit_actions, "Preview Selected Objects", "Auto Fit Unassigned"),
            (self.check_refit, "Regenerate", "Generate Preview"),
            (self.check_stairs, "skip the preview", "Generate Preview"),
        ):
            with self.subTest(stale=stale), self.assertRaises(AssertionError):
                check(self.manual.replace(old, stale))
