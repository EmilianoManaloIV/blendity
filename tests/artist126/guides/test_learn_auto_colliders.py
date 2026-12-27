# SPDX-License-Identifier: GPL-2.0-or-later

import re
import unittest
from pathlib import Path


EDITOR = Path(__file__).resolve().parents[3] / "src/editor"


class AutoCollidersLearn(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        lessons = (EDITOR / "lessons.cpp").read_text(encoding="utf-8")
        _, cls.lesson, _ = re.split(
            r"(?m)^# Keep a doorway open\n|^# Live Link: levels of detail and colliders\n", lessons
        )

    def test_doorway_section_stays_separate(self):
        self.assertNotRegex(self.lesson, r"(?m)^# ")
        self.assertIn("docs/guides/auto-colliders.md", self.lesson)

    def test_advanced_preview_checks_pending_clearance_before_applying(self):
        text = " ".join(self.lesson.split())
        self.assertRegex(text, r"^Outside Play and Edit Mode, select one static mesh with no collider")
        self.assertRegex(text, r"Add Component > Auto Colliders.*Advanced Preview.*Architecture.*"
                               r"Generate Preview.*Preview to Collision only\b.*Route clearance.*"
                               r"Start feet.*End feet.*Check Supported Segment.*only the pending shapes.*"
                               r"Apply Pending Parts.*one Undo step")

    def test_single_mesh_fit_is_immediate_but_preview_needs_apply(self):
        self.assertRegex(self.lesson, r"one eligible mesh, Auto Fit Collision applies the fit immediately")
        self.assertRegex(self.lesson, r"inspect a basic fit first.*Preview Colliders.*Apply Compound.*"
                                      r"existing basic fit.*Replace Compound")

    def test_batch_saves_checked_rows_or_discards_preview(self):
        self.assertRegex(self.lesson, r"several meshes.*Preview Selected Objects.*Check the ready rows.*"
                                      r"Apply Checked Objects to save.*Cancel Batch to discard the preview")

    def test_lesson_uses_inspector_labels(self):
        controls = {
            "world_kit.cpp": ("Auto Fit Collision", "Preview Colliders", "Apply Compound",
                              "Replace Compound", "Advanced Preview"),
            "ac123/inspector.cpp": ("Generate Preview", "Collision only", "Route clearance",
                                    "Check Supported Segment", "Apply Pending Parts",
                                    "Preview Selected Objects", "Apply Checked Objects", "Cancel Batch"),
        }
        for path, labels in controls.items():
            source = (EDITOR / path).read_text(encoding="utf-8")
            for label in labels:
                with self.subTest(label=label):
                    self.assertIn(f'"{label}"', source)
                    self.assertIn(label, self.lesson)


if __name__ == "__main__":
    unittest.main()
