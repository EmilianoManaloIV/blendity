# SPDX-License-Identifier: GPL-2.0-or-later

import os
import re
import tempfile
import unittest
from pathlib import Path
from urllib.parse import unquote, urlsplit


ROOT = Path(__file__).resolve().parents[3]
GUIDE = ROOT / "docs/guides/artist126/README.md"
DESTINATIONS = {
    "Unity": ("GUIDs", "UV2", "Built-in", "URP", "HDRP", "VRChat", "absent", "mismatched"),
    "Unreal": ("Actor identity", "material sections", "collision", "recapture", "rebuild"),
    "Godot": ("Node ownership", "UV2", "Forward+", "Mobile", "Compatibility", "local GI"),
    "Blender": ("corner UV", "packed", "Cycles", "EEVEE", "metadata"),
}


def section(text, heading):
    _, separator, body = text.partition(f"\n## {heading}\n")
    if not separator:
        raise AssertionError(f"Missing guide section {heading!r}")
    return body.partition("\n## ")[0]


def local_link_errors(text, directory):
    errors = []
    for link in re.findall(r"\]\(([^)]+)\)", text):
        parts = urlsplit(link)
        if parts.scheme or parts.netloc:
            continue
        target = (directory / unquote(parts.path)).resolve() if parts.path else GUIDE
        if not target.is_relative_to(ROOT) or not target.is_file():
            errors.append(link)
            continue
        if parts.fragment:
            headings = re.findall(r"^#{1,6} (.+)$", target.read_text(encoding="utf-8"), re.M)
            anchors = {re.sub(r"[^\w -]", "", title.lower()).replace(" ", "-") for title in headings}
            if unquote(parts.fragment) not in anchors:
                errors.append(link)
    return errors


def compatibility_rows(text):
    table = section(text, "Destination compatibility checks")
    return [
        tuple(cell.strip() for cell in line.strip("|").split("|"))
        for line in table.splitlines()
        if line.startswith("| [")
    ]


def unsupported_statuses(text):
    return [(row[0], row[-1]) for row in compatibility_rows(text) if row[-1] != "Unverified"]


class CandidateGuideTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.guide = GUIDE.read_text(encoding="utf-8")

    def assert_terms(self, text, *terms):
        for term in terms:
            with self.subTest(term=term):
                self.assertIn(term.casefold(), text.casefold())

    def temporary_copy(self, text):
        with tempfile.TemporaryDirectory(dir=Path(__file__).parent) as directory:
            file = Path(directory) / GUIDE.name
            file.write_text(text, encoding="utf-8")
            return file.read_text(encoding="utf-8")

    def test_published_guide_references_resolve(self):
        self.assertEqual(local_link_errors(self.guide, GUIDE.parent), [])

    def test_missing_file_and_missing_heading_are_detected(self):
        changed = self.temporary_copy(
            self.guide + "\n[Missing file](../missing-guide.md)"
            + "\n[Missing heading](../projects.md#missing-heading)\n"
        )
        self.assertEqual(
            local_link_errors(changed, GUIDE.parent),
            ["../missing-guide.md", "../projects.md#missing-heading"],
        )

    def test_four_destinations_have_native_and_renderer_checks(self):
        rows = compatibility_rows(self.guide)
        self.assertEqual(len(rows), len(DESTINATIONS))
        destinations = []
        for row in rows:
            self.assertEqual(len(row), 4)
            destination, native, rendered, _ = row
            name = destination.split("]", 1)[0].removeprefix("[")
            destinations.append(name)
            self.assertTrue(native)
            self.assertTrue(rendered)
            self.assert_terms(native + " " + rendered, *DESTINATIONS[name])
        self.assertCountEqual(destinations, DESTINATIONS.keys())

    def test_support_and_release_claims_wait_for_frozen_evidence(self):
        self.assertEqual(unsupported_statuses(self.guide), [])
        self.assert_terms(
            section(self.guide, "Destination compatibility checks"),
            "native and rendered evidence", "frozen revision", "offline reopening",
        )
        self.assert_terms(
            section(self.guide, "Candidate release notes"),
            "planned", "frozen revision", "supported versions", "recovery evidence",
        )

    def test_positive_compatibility_claim_is_detected(self):
        changed = self.temporary_copy(self.guide.replace("| Unverified |", "| Supported |", 1))
        self.assertEqual(
            unsupported_statuses(changed), [("[Unity](../../../bridges/unity/README.md)", "Supported")]
        )

    def test_office_ceiling_steps_cover_preview_edit_save_and_reopen(self):
        self.assert_terms(
            section(self.guide, "Office Ceiling rehearsal"),
            "prepare NEW_DIRECTORY", "verify", "four distinct corners", "off-centre stripe",
            "preview", "final pattern", "scale and orientation", "same faces", "save and reopen",
            "floor", "shared wall texture", "local material", "large texture upload", "Undo",
            "late result", "staircase", "older branch", "pauses", "all four connected",
            "slow receiver", "reconnect each one individually", "clean import",
        )

    def test_cancellation_and_offline_rollback_preserve_existing_data(self):
        self.assert_terms(
            section(self.guide, "Migrate on copies"),
            "closed backup", "external dependencies", "read-only originals", "original file hashes",
            "the previous version", "Preview Bridge Changes", "isolated Blender installation",
        )
        self.assert_terms(
            section(self.guide, "Office Ceiling rehearsal"),
            "discard transparency", "without applying", "untouched inputs", "texture hashes", "alpha",
        )
        self.assert_terms(
            section(self.guide, "Cancel and roll back"),
            "pre-upgrade project", "reopen offline", "previous editor and bridge",
            "Unity", "Unreal", "Godot", "Blender", "local edits", "source texture hashes",
        )

    def test_diagnostics_distinguish_connection_from_rendered_result(self):
        self.assert_terms(
            section(self.guide, "Diagnose an update"),
            "Window > Live Link", "Disconnect", "Connect", "livelink status",
            "Compare captures", "Copy JSON report", "livelink compare report", "actual capture",
            "expected and observed scene revisions", "receiver version", "renderer",
            "source hashes", "flat control", "moving the light",
        )

    def learn_copy(self):
        body = section(self.guide, "Learn copy")
        match = re.search(r"\x60{3}text\n(.+?)\n\x60{3}", body, re.S)
        self.assertIsNotNone(match, "Learn copy needs a fenced lesson")
        return match.group(1)

    def test_compact_learn_lesson_has_action_and_cancellation_answer(self):
        title, body, action, question = self.learn_copy().splitlines()
        self.assertTrue(title.startswith("# ") and "Office Ceiling" in title)
        self.assertLessEqual(len(body.split()), 40)
        self.assert_terms(body, "copies", "only to the ceiling", "reopen", "offline")
        self.assertEqual(action.split(" | ")[0], "! window:Live Link")
        prompt, answer = question.split(" | ")
        self.assertTrue(prompt.startswith("? "))
        self.assert_terms(prompt, "transparency")
        self.assert_terms(answer, "Cancel", "preserves it")

    def test_joined_learn_lesson_matches_guide(self):
        source = (ROOT / "src/editor/lessons.cpp").read_text(encoding="utf-8")
        copy = self.learn_copy()
        title = copy.splitlines()[0]
        if title not in source and os.environ.get("BLENDITY_REQUIRE_GUIDE_LESSON") != "1":
            self.skipTest("Hub Learn change is pending in this checkout")
        category = re.search(
            r'\{"Assets, Scenes and Files", "[^"]+", R"\(\n(.*?)\n\)", "assets"\}', source, re.S
        )
        self.assertIsNotNone(category, "The Learn lesson needs the Assets, Scenes and Files category")
        self.assertIn(copy, category.group(1))


if __name__ == "__main__":
    unittest.main()
