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
    table = section(text, "Choose a lighting fallback")
    return [
        tuple(cell.strip() for cell in line.strip("|").split("|"))
        for line in table.splitlines()
        if line.startswith("| [")
    ]


# The old status column and planned release notes were removed in 1448.
# Check the actual claims in each trial and the shared limits instead.
def room_claim_errors(text):
    room = section(text, "What the room tests showed")
    trials = dict(re.findall(r"^- \*\*(\w+)\*\* (.+)$", room, re.M))
    required = {
        "3559": ("1.2.5 bridge handshakes", "Independent review", "all four",
                 "ceiling texture change", "stair deletion", "reconnected separately",
                 "offline", "fresh import", "checked room data"),
        "901f": ("1.2.6 bridges", "dedicated sender", "that revision’s Full build objects",
                 "all four automated observation checks passed", "Manual review is pending"),
        "e9ae": ("1.2.6 bridge archives", "dedicated sender", "e9ae source",
                 "901f Full build objects", "extra test instrumentation", "all four automated observation checks passed",
                 "Independent review confirmed the first room trial only",
                 "changed ceiling", "unchanged walls", "individual reconnects", "save",
                 "offline reopen", "fresh import", "removed the editable stair", "kept the baked stair"),
    }
    errors = []
    for revision, terms in required.items():
        if any(term.casefold() not in trials.get(revision, "").casefold() for term in terms):
            errors.append(revision)
    if len(re.findall(r"^- \*\*\w+\*\* ", room, re.M)) != len(required):
        errors.append("trial count")
    if "independent review" in trials.get("901f", "").casefold():
        errors.append("901f review")
    limits = room.partition("\n- ")[0]
    if not re.search(
        r"collider removal, renderer and package compatibility, matched renders, "
        r"paired recovery and the installed GUI unverified", limits
    ):
        errors.append("limits")
    if re.search(r"\b(supported|qualified|certified|release[- ]ready|release approved)\b", room, re.I):
        errors.append("support claim")
    return errors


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
            self.assertEqual(len(row), 3)
            destination, native, rendered = row
            name = destination.split("]", 1)[0].removeprefix("[")
            self.assertEqual(destination, f"[{name}](../../../bridges/{name.lower()}/README.md)")
            destinations.append(name)
            self.assertTrue(native)
            self.assertTrue(rendered)
            self.assert_terms(native + " " + rendered, *DESTINATIONS[name])
        self.assertCountEqual(destinations, DESTINATIONS.keys())

    def test_each_destination_has_a_local_fallback(self):
        fallback = {
            "Unity": ("disconnect", "Bake Lighting in Scene Copy", "keep lights live"),
            "Unreal": ("transient", "Lightmass", "saved Static Mesh", "lightmap UVs"),
            "Godot": ("live lights", "Forward+", "LightmapGI", "persistent meshes", "UV2"),
            "Blender": ("EEVEE", "Cycles", "disconnect", "duplicate", "outside the linked collection"),
        }
        self.assert_terms(
            section(self.guide, "Choose a lighting fallback"),
            "material UVs", "non-overlapping UV2", "baked lighting",
        )
        for destination, _, action in compatibility_rows(self.guide):
            name = destination.split("]", 1)[0].removeprefix("[")
            self.assert_terms(action, *fallback[name])

    def test_room_trials_distinguish_handshakes_observations_and_review(self):
        self.assertEqual(room_claim_errors(self.guide), [])
        self.assert_terms(
            section(self.guide, "What the room tests showed"),
            "Unity 2022.3.22f1", "Unreal 5.8.4", "Godot 4.7.2-stable", "Blender 5.2.2 LTS",
            "one room fixture", "dedicated test sender", "Godot", "shutdown",
            "live editor reported four", "clean import reported two", "cause is unknown",
        )
        self.assertNotIn("## Candidate release notes", self.guide)
        self.assertNotIn("frozen revision", self.guide)

    def test_overstated_room_claims_are_detected(self):
        for before, after, error in (
            ("1.2.5 bridge handshakes", "1.2.6 bridge handshakes", "3559"),
            ("Manual review is pending", "Independent review passed", "901f"),
            ("901f Full build objects", "e9ae Full build objects", "e9ae"),
            ("first room trial only", "all recovery trials", "e9ae"),
            ("matched renders", "matched renders verified", "limits"),
            ("paired recovery", "paired recovery passed", "limits"),
            ("installed GUI unverified", "installed GUI verified", "limits"),
            ("one room fixture", "one supported release", "support claim"),
            ("one room fixture", "one release-ready fixture", "support claim"),
        ):
            with self.subTest(claim=after):
                changed = self.temporary_copy(self.guide.replace(before, after, 1))
                self.assertIn(error, room_claim_errors(changed))

    def test_unity_lighting_override_warns_before_connecting(self):
        migration = section(self.guide, "Migrate on copies")
        self.assert_terms(
            migration, "Before connecting Unity", "back up the saved scene and its lighting",
            "Window > Blendity Live Link > Override Unity Lightmaps", "Leave it off",
            "incoming bake", "on reconnect", "whole scene", "including unlinked objects",
            "stops future overrides", "does not restore previous lighting",
        )
        self.assertLess(migration.index("Override Unity Lightmaps"), migration.index("first sync"))

    def test_keep_original_mesh_preserves_the_copy_and_expiry_setting(self):
        recovery = section(self.guide, "Diagnose an update").split(
            "### Keep a Unity mesh after an interruption", 1
        )[1]
        self.assert_terms(
            recovery, "Expire after", "off while investigating", "permanently delete",
            "Recheck unused Unity meshes", "object number", "level of detail",
            "Keep original mesh", "unchanged mesh in place", "future paired writes",
            "original is missing", "Restore mesh", "conflict", "leave the files in place",
            "recovery copy and expiry setting unchanged", "Recovery retention (days)", "confirm **Enable**",
        )

    def test_collision_changes_require_a_fit_and_contact_check(self):
        self.assert_terms(
            section(self.guide, "Check collision after a mesh edit"),
            "Inspector > Add Component > Auto Colliders", "Advanced Preview",
            "Automatic refit preview", "Basic fit", "Preview Colliders",
            "saved advanced compound", "Collision updates", "Adaptive", "Continuous",
            "Manual", "Regenerate", "Apply Pending Parts", "fit in Play", "test contacts",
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
