# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the asset safety checker with isolated synthetic evidence."""
from copy import deepcopy
from itertools import product
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tools.artist126.fidelity import assets


SCRIPT = ROOT / "tools" / "artist126" / "fidelity" / "assets.py"
ENGINES = ("unity", "unreal", "godot", "blender")
INTERMEDIATE = {
    "protected-restore": ("removed",),
    "protected-unlink": ("removed",),
    "two-way-confirm": ("removed",),
    "two-way-decline": ("removed",),
    "automatic-restore": ("removed",),
    "source-delete": ("retired", "late"),
    "source-undo": ("retired", "late"),
    "closed-scene": ("closed",),
    "partial-sync": ("partial",),
    "offline-delete": ("offline", "reconnecting"),
    "branch-sync": ("paused", "preview"),
    "branch-rollback": ("paused", "failed"),
    "legacy": ("scan",),
    "duplicate-name": ("scan",),
    "duplicate-id": ("scan",),
    "engine-rename": ("renamed",),
    "cleanup-permission": ("attempt",),
    "cleanup-interrupted": ("attempt",),
    "restore": ("attempt",),
    "restore-conflict": ("attempt",),
    "expiry-default": ("boundary",),
    "expiry-custom": ("boundary",),
    "expiry-reference": ("boundary", "guard"),
    "expiry-edit": ("boundary", "guard"),
}
CHANGED_SHA = "f" * 64


class AssetSafetyAcceptance(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.valid_capture = assets.fixture()
        cls.index = {(row["mode"], row["engine"], row["scenario"]): index
                     for index, row in enumerate(cls.valid_capture["rows"])}

    def setUp(self):
        self.capture = dict(self.valid_capture, rows=list(self.valid_capture["rows"]))

    def edit_row(self, case, mode="independent", engine="unity"):
        index = self.index[mode, engine, case]
        row = deepcopy(self.valid_capture["rows"][index])
        self.capture["rows"][index] = row
        return row

    def rejects(self, message=""):
        with self.assertRaisesRegex(ValueError, message):
            assets.check(self.capture)

    def test_every_engine_covers_each_scenario_alone_and_together(self):
        assets.check(self.capture)
        expected = set(product(("independent", "simultaneous"), ENGINES, INTERMEDIATE))
        self.assertEqual(set(self.index), expected)
        self.assertEqual(len(self.capture["rows"]), len(expected))
        for row in self.capture["rows"]:
            self.assertEqual(set(row["phases"]),
                             {"before", *INTERMEDIATE[row["scenario"]], "after", "reopen"})

    def test_matrix_rejects_missing_duplicate_and_split_receiver_sessions(self):
        index = self.index["independent", "blender", "expiry-custom"]
        row = self.capture["rows"].pop(index)
        self.rejects("missing asset matrix rows")
        self.capture["rows"].insert(index, row)
        self.capture["rows"].append(row)
        self.rejects("duplicate matrix row")
        self.capture["rows"].pop()
        self.edit_row("branch-sync", "simultaneous", "unreal")["session"] += "-split"
        self.rejects("missing simultaneous receivers")

    def test_simultaneous_receivers_agree_on_source_and_keep_distinct_destinations(self):
        row = self.edit_row("source-delete", "simultaneous", "godot")
        for phase in row["phases"].values():
            phase["source"]["hall/door"] = CHANGED_SHA
        self.rejects("simultaneous source inventories")
        row = self.edit_row("source-delete", "simultaneous", "godot")
        row["scope"]["destination"] = "unity-project"
        for phase in row["phases"].values():
            phase["identity"]["destination"] = "unity-project"
        self.rejects("destination identities disagree")

    def test_local_child_cannot_silently_lose_a_bound_asset(self):
        for case in ("expiry-default", "source-delete"):
            with self.subTest(case=case):
                for phase in self.edit_row(case)["phases"].values():
                    phase["objects"]["local-child"]["bindings"] = ["stairs-mesh"]
                self.rejects("native binding contradicts")
                self.setUp()

    def test_dangling_native_binding_is_never_valid(self):
        for phase in self.edit_row("partial-sync")["phases"].values():
            phase["objects"]["helper"]["bindings"] = ["missing"]
        self.rejects("bindings missing from catalog")

    def test_simultaneous_delete_revision_agrees_before_undo(self):
        for engine in ENGINES:
            phases = self.edit_row("source-undo", "simultaneous", engine)["phases"]
            for name in ("after", "reopen"):
                phases[name]["revision"] = 50
            if engine == "godot":
                for name in ("retired", "late"):
                    phases[name]["revision"] = 45
        self.rejects("simultaneous source inventories")

    def test_simultaneous_sync_applies_the_same_checked_out_branch(self):
        phases = self.edit_row("branch-sync", "simultaneous", "godot")["phases"]
        phases["preview"]["branch"] = "refs/heads/different"
        for name in ("after", "reopen"):
            phases[name].update(branch="refs/heads/different", receiver_branch="refs/heads/different")
        self.rejects("simultaneous")

    def test_reopening_keeps_the_same_project_destination_scene_and_owner_ids(self):
        for key, changed in (("project", "other-project"), ("destination", "other-project"),
                             ("scenes", {"hall": "other-hall", "room": "room"}),
                             ("owners", {"door": "other-door", "stairs": "stairs", "floor": "floor"})):
            with self.subTest(key=key):
                row = self.edit_row("engine-rename", engine="blender")
                row["phases"]["reopen"]["identity"][key] = changed
                self.rejects("identity changed")

    def test_every_deletion_policy_requires_its_own_decision_and_preserves_source_when_declined(self):
        for case in ("protected-restore", "protected-unlink", "automatic-restore",
                     "two-way-confirm", "two-way-decline"):
            with self.subTest(case=case):
                phases = self.edit_row(case)["phases"]
                phases["after"]["decision"] = None
                self.rejects("contradictory phase context")
                self.edit_row(case)
        phases = self.edit_row("two-way-decline")["phases"]
        del phases["after"]["source"]["room/stairs"]
        self.rejects("inconsistent inventory fields: source")

    def test_source_delete_retires_staircase_helpers_and_preserves_real_door_binding(self):
        phases = self.edit_row("source-delete")["phases"]
        phases["retired"]["objects"]["helper"] = phases["before"]["objects"]["helper"]
        self.rejects("inconsistent inventory fields: objects")
        phases = self.edit_row("source-delete")["phases"]
        phases["retired"]["objects"]["door"]["bindings"].remove("oak")
        self.rejects("native and catalog bindings differ")
        phases = self.edit_row("source-delete")["phases"]
        phases["retired"]["assets"]["oak"]["users"] = []
        phases["retired"]["objects"]["door"]["bindings"].remove("oak")
        self.rejects("inconsistent inventory fields")

    def test_recovery_preserves_paths_bytes_and_metadata_and_leaves_local_assets_usable(self):
        for role, field, changed in (
            ("stairs-mesh", "original_path", "Other/Stairs.mesh"),
            ("stairs-mesh", "sha256", CHANGED_SHA),
            ("stairs-mesh", "metadata", CHANGED_SHA),
            ("oak", "metadata", CHANGED_SHA),
            ("local", "path", "Artist/Other.png"),
            ("legacy", "sha256", CHANGED_SHA),
        ):
            with self.subTest(role=role, field=field):
                phase = self.edit_row("source-delete")["phases"]["after"]
                phase["assets"][role][field] = changed
                if field == "path":
                    phase["assets"][role]["original_path"] = changed
                self.rejects("inconsistent inventory fields: assets")
        phases = self.edit_row("source-delete")["phases"]
        phases["reopen"]["objects"]["local-child"]["metadata"] = CHANGED_SHA
        self.rejects("reopen.*inconsistent inventory fields: objects")

    def test_undo_restores_catalog_and_rejects_stale_staircase_work(self):
        phases = self.edit_row("source-undo")["phases"]
        phases["late"]["queued"] = phases["before"]["queued"]
        self.rejects("late.*inconsistent inventory fields: queued")
        phases = self.edit_row("source-undo")["phases"]
        phases["after"]["revision"] = phases["retired"]["revision"]
        self.rejects("missing authoritative Undo revision")
        phases = self.edit_row("source-undo")["phases"]
        phases["reopen"]["assets"]["stairs-mesh"]["metadata"] = CHANGED_SHA
        self.rejects("reopen.*inconsistent inventory fields: assets")

    def test_closed_offline_and_partial_inventories_cannot_authorize_cleanup(self):
        for case, name in (("closed-scene", "closed"), ("partial-sync", "partial"),
                           ("offline-delete", "offline"), ("offline-delete", "reconnecting")):
            with self.subTest(case=case, phase=name):
                phases = self.edit_row(case)["phases"]
                del phases[name]["assets"]["legacy"]
                self.rejects("inconsistent inventory fields: assets")
                phases = self.edit_row(case)["phases"]
                phases[name]["inventory"] = "complete"
                self.rejects("wrong observed scope")
                self.edit_row(case)

    def test_paused_checkout_lists_add_edit_delete_and_waits_for_explicit_sync(self):
        phases = self.edit_row("branch-sync")["phases"]
        del phases["paused"]["assets"]["legacy"]
        self.rejects("paused.*inconsistent inventory fields: assets")
        for change in ("additions", "changes", "deletions"):
            with self.subTest(change=change):
                phases = self.edit_row("branch-sync")["phases"]
                phases["preview"]["delta"][change].clear()
                self.rejects("paused diff disagrees")
        phases = self.edit_row("branch-sync")["phases"]
        phases["after"]["sync_approval"] = None
        self.rejects("missing explicit Sync action")
        phases = self.edit_row("branch-sync")["phases"]
        phases["after"]["assets"]["ceiling"]["sha256"] = CHANGED_SHA
        self.rejects("explicit sync missed checked-out file bytes")
        phases = self.edit_row("branch-sync")["phases"]
        phases["after"]["assets"]["ceiling"]["metadata"] = CHANGED_SHA
        self.rejects("inconsistent inventory fields: assets")

    def test_failed_checkout_keeps_previous_branch_and_capture_requires_reopen(self):
        phases = self.edit_row("branch-rollback")["phases"]
        phases["after"]["branch"] = "refs/heads/failed"
        self.rejects("inconsistent inventory fields: branch")
        phases = self.edit_row("branch-rollback")["phases"]
        del phases["reopen"]
        self.rejects("expected fields")

    def test_legacy_scan_replaces_only_the_proven_blank_and_keeps_ambiguous_assets(self):
        phases = self.edit_row("legacy")["phases"]
        phases["before"]["assets"]["placeholder"]["sha256"] = CHANGED_SHA
        self.rejects("expected a proven owned blank")
        phases = self.edit_row("legacy")["phases"]
        phases["after"]["assets"]["legacy"]["sha256"] = CHANGED_SHA
        self.rejects("inconsistent inventory fields: assets")
        self.edit_row("legacy")
        for case in ("duplicate-name", "duplicate-id"):
            with self.subTest(case=case):
                phases = self.edit_row(case)["phases"]
                phases["after"]["assets"]["shadow"]["metadata"] = CHANGED_SHA
                self.rejects(case)
                self.edit_row(case)

    def test_native_rename_keeps_catalog_identity_and_rejects_unsafe_or_overlapping_paths(self):
        for path in ("../Oak.png", "/Oak.png", "Textures/CON.png", "Textures/Ceiling.png"):
            with self.subTest(path=path):
                phase = self.edit_row("engine-rename")["phases"]["renamed"]
                phase["assets"]["oak"].update(path=path, original_path=path)
                self.rejects("invalid relative path|overlapping paths")
        phase = self.edit_row("engine-rename")["phases"]["renamed"]
        phase["assets"]["oak"]["native_id"] = "other-guid"
        self.rejects("inconsistent inventory fields: assets")

    def test_restore_returns_to_original_path_and_never_overwrites_a_conflict(self):
        phase = self.edit_row("restore")["phases"]["after"]
        phase["assets"]["stairs-mesh"].update(path="Other/Stairs.mesh", original_path="Other/Stairs.mesh")
        self.rejects("inconsistent inventory fields: assets")
        self.edit_row("restore")
        phase = self.edit_row("restore-conflict")["phases"]["after"]
        phase["assets"]["conflict"]["sha256"] = CHANGED_SHA
        self.rejects("inconsistent inventory fields: assets")

    def test_denied_or_interrupted_cleanup_keeps_files_and_native_metadata(self):
        for case in ("cleanup-permission", "cleanup-interrupted"):
            with self.subTest(case=case):
                phases = self.edit_row(case)["phases"]
                del phases["attempt"]["assets"]["stairs-mesh"]
                self.rejects("attempt.*inconsistent inventory fields: assets")
                phases = self.edit_row(case)["phases"]
                phases["after"]["assets"]["stairs-mesh"]["metadata"] = CHANGED_SHA
                self.rejects("after.*inconsistent inventory fields: assets")
                self.edit_row(case)

    def test_recovery_expires_only_at_the_default_or_custom_boundary(self):
        for case in ("expiry-default", "expiry-custom"):
            with self.subTest(case=case):
                phases = self.edit_row(case)["phases"]
                phases["boundary"]["utc"] -= 1
                self.rejects("wrong retention setting or boundary")
                phases = self.edit_row(case)["phases"]
                del phases["boundary"]["assets"]["stairs-mesh"]
                self.rejects("boundary.*inconsistent inventory fields: assets")
                phases = self.edit_row(case)["phases"]
                phases["after"]["assets"]["stairs-mesh"] = phases["before"]["assets"]["stairs-mesh"]
                self.rejects("after.*inconsistent inventory fields: assets")
                self.edit_row(case)

    def test_last_minute_reference_and_edited_bytes_protect_recovered_assets(self):
        phases = self.edit_row("expiry-reference")["phases"]
        phases["guard"]["assets"]["stairs-mesh"]["users"] = []
        phases["guard"]["objects"]["door"]["bindings"].remove("stairs-mesh")
        self.rejects("guard.*inconsistent inventory fields")
        phases = self.edit_row("expiry-reference")["phases"]
        del phases["after"]["assets"]["stairs-mesh"]
        phases["after"]["objects"]["door"]["bindings"].remove("stairs-mesh")
        self.rejects("after.*inconsistent inventory fields")
        self.edit_row("expiry-reference")
        phases = self.edit_row("expiry-edit")["phases"]
        phases["guard"]["assets"]["stairs-mesh"]["sha256"] = phases["before"]["assets"]["stairs-mesh"]["sha256"]
        self.rejects("expected freshly edited bytes")
        phases = self.edit_row("expiry-edit")["phases"]
        del phases["after"]["assets"]["stairs-mesh"]
        self.rejects("after.*inconsistent inventory fields: assets")

    def test_cli_fixture_is_repeatable_and_candidate_checks_evidence_read_only(self):
        def run(*args):
            return subprocess.run([sys.executable, "-B", str(SCRIPT), *args],
                                  capture_output=True, check=False)

        fixture = run("--fixture")
        self.assertEqual(fixture.returncode, 0, fixture.stderr)
        self.assertEqual(run("--fixture").stdout, fixture.stdout)
        with TemporaryDirectory() as folder:
            path = Path(folder) / "capture.json"
            path.write_bytes(fixture.stdout)
            result = run(str(path))
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn(b"synthetic capture passed 192 asset safety rows", result.stdout)
            for candidate in ("0" * 40, "a" * 8):
                with self.subTest(candidate=candidate):
                    result = run("--candidate", candidate, str(path))
                    self.assertNotEqual(result.returncode, 0)
                    self.assertEqual(path.read_bytes(), fixture.stdout)
            # Exercise the CLI's declared native envelope independently of its provenance.
            native = dict(self.capture, kind="native", candidate="a" * 40)
            content = json.dumps(native).encode("utf-8")
            path.write_bytes(content)
            result = run("--candidate", "b" * 40, str(path))
            self.assertNotEqual(result.returncode, 0)
            self.assertIn(b"expected native evidence for the requested candidate", result.stderr)
            result = run("--candidate", "a" * 40, str(path))
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(path.read_bytes(), content)
            malformed = content.replace(b'"version": 1', b'"version": 1, "version": 1', 1)
            path.write_bytes(malformed)
            result = run(str(path))
            self.assertNotEqual(result.returncode, 0)
            self.assertIn(b"duplicate JSON field", result.stderr)
            self.assertEqual(path.read_bytes(), malformed)
