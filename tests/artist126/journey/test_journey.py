# SPDX-License-Identifier: GPL-2.0-or-later
"""Synthetic checks for the journey evidence gate."""

import copy
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from tools.artist126.journey import journey


REVISION = "a" * 40
OLDER = "b" * 40


class JourneyEvidenceTest(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name).resolve()
        self.data = journey.template()
        self.data["revision"] = REVISION
        for name in self.data["references"]:
            self.data["references"][name] = dict(self.artifact(name), revision=REVISION)
        for number, (persona, participant) in enumerate(self.data["participants"].items(), 1):
            participant["code"] = f"P{number:02}"
            for task, (row,) in participant["tasks"].items():
                row.update(revision=REVISION, outcome="pass",
                           observation=f"Synthetic outcome for {task}",
                           checks=dict.fromkeys(row["checks"], True),
                           evidence=self.artifact(f"{persona}-{task}"))

    def artifact(self, name):
        path = self.root / f"{name}.txt"
        path.write_text(f"Synthetic evidence {name}", encoding="utf-8")
        return {"path": path.name, "sha256": journey.sha256(path)}

    def check(self):
        journey.check(self.data, self.root, REVISION)

    def attempts(self, task="recover_conflict", persona="first_time_contributor"):
        return self.data["participants"][persona]["tasks"][task]

    def record_retry(self, outcome):
        rows = self.attempts()
        original = copy.deepcopy(rows[0])
        original.update(revision=OLDER, outcome=outcome,
                        evidence=self.artifact(f"first-{outcome}"))
        original["checks"]["resolution_fresh_status"] = False
        rows.insert(0, original)
        rows[1]["change"] = {
            "summary": "Synthetic remedy",
            "evidence": self.artifact(f"remedy-{outcome}"),
        }

    def test_complete_journeys_pass_shape_check(self):
        self.check()

    def test_first_time_contributor_cannot_cover_experienced_artist(self):
        del self.data["participants"]["experienced_artist"]
        with self.assertRaisesRegex(ValueError, "participant coverage"):
            self.check()

    def test_participant_codes_are_distinct(self):
        self.data["participants"]["experienced_artist"]["code"] = "P01"
        with self.assertRaisesRegex(ValueError, "distinct anonymous participant"):
            self.check()

    def test_skipped_task_blocks_journey(self):
        self.attempts("reset_workspace").clear()
        with self.assertRaisesRegex(ValueError, "reset_workspace: no attempts"):
            self.check()

    def test_empty_observation_blocks_journey(self):
        self.attempts("model")[0]["observation"] = " "
        with self.assertRaisesRegex(ValueError, "missing observation"):
            self.check()

    def test_unconfirmed_recovery_blocks_journey(self):
        self.attempts()[0]["checks"]["both_versions_usable"] = None
        with self.assertRaisesRegex(ValueError, "unconfirmed both_versions_usable"):
            self.check()

    def test_latest_failure_blocks_journey(self):
        self.attempts()[0]["outcome"] = "fail"
        with self.assertRaisesRegex(ValueError, "latest attempt is fail"):
            self.check()

    def test_failed_attempt_is_kept_with_verified_retest(self):
        self.record_retry("fail")
        self.check()
        self.attempts()[1]["change"] = None
        with self.assertRaisesRegex(ValueError, "retest needs a fix or remedy"):
            self.check()

    def test_cancelled_attempt_is_kept_with_verified_retest(self):
        self.record_retry("cancelled")
        self.check()
        self.attempts()[1]["change"]["evidence"] = self.artifact("wrong-fix")
        (self.root / "wrong-fix.txt").unlink()
        with self.assertRaisesRegex(ValueError, "evidence missing"):
            self.check()

    def test_retest_remedy_cannot_reuse_observation_or_dependency(self):
        self.record_retry("fail")
        original, retest = self.attempts()
        for evidence, message in (
                (original["evidence"], "fix reuses observation"),
                (self.data["references"]["089_patterned_room"], "fix reuses observation"),
                (self.attempts("reset_workspace")[0]["evidence"], "reused evidence")):
            with self.subTest(path=evidence["path"]):
                retest["change"]["evidence"] = evidence
                with self.assertRaisesRegex(ValueError, message):
                    self.check()

    def test_separate_retests_can_share_the_same_remedy(self):
        self.record_retry("fail")
        retest = self.attempts("reset_workspace")[0]
        failure = copy.deepcopy(retest)
        failure.update(outcome="cancelled", evidence=self.artifact("reset-cancelled"))
        self.attempts("reset_workspace").insert(0, failure)
        retest["change"] = copy.deepcopy(self.attempts()[1]["change"])
        self.check()

    def test_stale_sheet_or_final_attempt_or_dependency_blocks_journey(self):
        for row, description in (
                (self.data, "wrong joined revision"),
                (self.attempts()[0], "stale latest attempt"),
                (self.data["references"]["088_accessibility"], "stale dependency")):
            with self.subTest(description=description):
                row["revision"] = OLDER
                with self.assertRaisesRegex(ValueError, description):
                    self.check()
                row["revision"] = REVISION

    def test_changed_or_reused_evidence_blocks_journey(self):
        row = self.attempts()[0]
        evidence = row["evidence"]
        row["evidence"] = self.attempts("model")[0]["evidence"]
        with self.assertRaisesRegex(ValueError, "reused evidence"):
            self.check()
        row["evidence"] = evidence
        (self.root / evidence["path"]).write_text("Changed evidence", encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "SHA-256 mismatch"):
            self.check()

    def test_recovery_evidence_stays_inside_worksheet_directory(self):
        self.attempts()[0]["evidence"]["path"] = "../external.txt"
        with self.assertRaisesRegex(ValueError, "path must be relative"):
            self.check()

    def test_cli_template_is_incomplete_and_completed_worksheet_can_pass(self):
        command = [sys.executable, "-B", journey.__file__]
        blank = subprocess.check_output(command + ["template"], text=True)
        sheet = self.root / "worksheet.json"
        check = command + ["check", str(sheet), "--revision", REVISION]
        for body, expected in ((blank, 1), (json.dumps(self.data), 0)):
            sheet.write_text(body, encoding="utf-8-sig")
            result = subprocess.run(check, capture_output=True, text=True, check=False)
            self.assertEqual(result.returncode, expected, result.stderr)

    def test_each_joined_dependency_report_is_required(self):
        references = self.data["references"]
        for name in tuple(references):
            with self.subTest(reference=name):
                report = references.pop(name)
                try:
                    with self.assertRaisesRegex(ValueError, "dependencies"):
                        self.check()
                finally:
                    references[name] = report

    def test_cancel_and_reopen_must_preserve_artist_work(self):
        for task, check in (("recover_conflict", "cancel_preserved_conflict"),
                            ("reset_workspace", "saved_room_reopens")):
            with self.subTest(task=task):
                row = self.attempts(task, persona="experienced_artist")[0]
                row["checks"][check] = False
                try:
                    with self.assertRaisesRegex(ValueError, f"unconfirmed {check}"):
                        self.check()
                finally:
                    row["checks"][check] = True

    def test_rechecking_preserves_the_worksheet_and_evidence(self):
        sheet = self.root / "worksheet.json"
        command = [sys.executable, "-B", journey.__file__, "check", str(sheet),
                   "--revision", REVISION]
        worksheet = json.dumps(self.data)
        duplicate_revision = '{"revision": "stale", ' + worksheet[1:]
        for body, expected in ((worksheet, 0), (duplicate_revision, 1)):
            with self.subTest(expected_exit=expected):
                sheet.write_text(body, encoding="utf-8")
                original = {path: path.read_bytes() for path in self.root.iterdir()}
                for _ in range(2):
                    result = subprocess.run(command, capture_output=True, text=True, check=False)
                    self.assertEqual(result.returncode, expected, result.stderr)
                    if expected:
                        self.assertIn("duplicate JSON key", result.stderr)
                    self.assertEqual(
                        {path: path.read_bytes() for path in self.root.iterdir()}, original)
