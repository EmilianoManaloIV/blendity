# SPDX-License-Identifier: GPL-2.0-or-later
"""Synthetic observations only. Exercise both transaction trees without pixel work."""
import hashlib
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import frozen
import material_proof as proof
from transaction.test_transaction import shot


class MaterialEvidence(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name).resolve()
        self.run = self.root / "run"
        self.run.mkdir()
        (self.run / "reference.log").write_bytes(b"log")
        for tick in (0, 66):
            folder = self.run / str(tick)
            folder.mkdir()
            for name in frozen.ORIGINALS:
                (folder / name).write_bytes(b"placeholder")
            for role, receipt in shot(tick).items():
                (folder / (role + ".json")).write_text(json.dumps(receipt))
            self.install(tick, "sender", "sender-slots-v1", "default", "123")
            self.install(tick, "receiver", "unity-renderers-v1", "linked-lit", "d"*64)

    def install(self, tick, role, observer, assignment, stamp):
        nonce = shot(tick)[role]["capture_id"]
        body = (f"{observer} {nonce} {('e' if tick == 0 else 'f')*64}\n10 0 1 120 {assignment} {stamp}\n"
                f"11 0 1 108 {assignment} {stamp}\n")
        self.bind(tick, role, body, stamp)

    def bind(self, tick, role, body, stamp="d"*64):
        folder = self.run / str(tick)
        raw = body.encode("ascii")
        (folder / (role + "-materials.txt")).write_bytes(raw)
        digest = hashlib.sha256(raw).hexdigest()
        receipt = dict(shot(tick)[role], state_before=digest, state_after=digest)
        (folder / (role + ".json")).write_text(json.dumps(receipt))
        if role == "receiver":
            applied = dict(capture_id=receipt["capture_id"], state=digest, materialKey=1, material=stamp)
            (folder / "receiver-state.json").write_text(json.dumps(applied))

    def replay(self, originals=None):
        identity = dict(originals=originals or frozen.receipts(self.run))
        with patch.object(proof.look_proof, "replay", return_value=dict(identity=identity, challenge="test")):
            return proof.replay(self.root, self.root, "a"*40, "editor", "unity")

    def test_complete_pair_remains_blocked(self):
        report = self.replay()
        self.assertEqual(report["status"], "blocked")
        self.assertEqual([frame["tick"] for frame in report["frames"]], [0, 66])
        for frame in report["frames"]:
            self.assertEqual(frame["observations"], dict(
                reference=dict(observer="sender-slots-v1", materials=["1"], overrides=[]),
                destination=dict(observer="unity-renderers-v1", materials=["1"], overrides=[])))
            self.assertEqual(frame["stamps"], dict(reference="123", destination="d"*64))

    def test_refreshed_receipts_cannot_hide_wrong_or_missing_assignments(self):
        for role in ("sender", "receiver"):
            name = role + "-materials.txt"
            body = (self.run / "66" / name).read_text()
            changes = [("11 ", "10 "), ("11 ", "12 "), (" 0 ", " 1 "), (" 1 ", " 2 "),
                       ("108 ", "107 "), ("default" if role == "sender" else "linked-lit", "override"),
                       ("b"*32, "a"*32), ("-v1", "-v2"), (body.splitlines()[2]+"\n", ""),
                       ("123" if role == "sender" else "d"*64, "9"*64)]
            for old, new in changes:
                with self.subTest(role=role, change=old), self.assertRaises(ValueError):
                    self.bind(66, role, body.replace(old, new, 1))
                    self.replay()
            self.bind(66, role, body)

    def test_consistent_new_material_after_wall_edit_is_rejected(self):
        self.install(66, "sender", "sender-slots-v1", "default", "456")
        with self.assertRaisesRegex(ValueError, "wall edit"):
            self.replay()
        self.install(66, "sender", "sender-slots-v1", "default", "123")
        self.install(66, "receiver", "unity-renderers-v1", "linked-lit", "f"*64)
        with self.assertRaisesRegex(ValueError, "wall edit"):
            self.replay()

    def test_applied_material_must_match_renderer_and_capture(self):
        path = self.run / "0/receiver-state.json"
        state = json.loads(path.read_text())
        for key, value in (("materialKey", True), ("materialKey", 2), ("material", "f"*64),
                           ("capture_id", "b"*32), ("state", "c"*64)):
            path.write_text(json.dumps(dict(state, **{key: value})))
            with self.subTest(key=key), self.assertRaises(ValueError):
                self.replay()

    def test_reused_underlying_state_with_fresh_nonce(self):
        for role in ("sender", "receiver"):
            path = self.run / "66" / (role + "-materials.txt")
            body = path.read_text()
            self.bind(66, role, body.replace("f"*64, "e"*64))
            with self.subTest(role=role), self.assertRaisesRegex(ValueError, "stale underlying"):
                self.replay()
            self.bind(66, role, body)

    def test_swapped_and_absent_reports(self):
        path = self.run / "0/sender-materials.txt"
        path.write_bytes((self.run / "66/sender-materials.txt").read_bytes())
        with self.assertRaisesRegex(ValueError, "fingerprint"):
            self.replay()
        path.unlink()
        with self.assertRaises((OSError, ValueError)):
            self.replay()

    def test_report_changed_during_replay(self):
        validate = frozen.validate_run

        def change_after_validation(root):
            shots = validate(root)
            path = root / "0/receiver-materials.txt"
            if check.call_count == 2:
                path.write_bytes(path.read_bytes().replace(b"linked-lit", b"override"))
            return shots

        with patch.object(frozen, "validate_run", side_effect=change_after_validation) as check:
            with self.assertRaisesRegex(ValueError, "changed material report"):
                self.replay()

    def test_stale_originals_and_mismatched_ack(self):
        originals = frozen.receipts(self.run)
        path = self.run / "66/ack.json"
        path.write_text(json.dumps(shot(0)["ack"]))
        with self.assertRaisesRegex(ValueError, "pilot changed"):
            self.replay(originals)
        with self.assertRaises(ValueError):
            self.replay()


if __name__ == "__main__":
    unittest.main()
