# SPDX-License-Identifier: GPL-2.0-or-later
"""Independent CPU checks for the Mansion sampler diagnostic."""
import json
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools/ll125/visual"))
import test_visual
from transaction.test_transaction import shot
import visual


class MansionSamplers(unittest.TestCase):
    def test_each_shot_keeps_the_path_seed_and_explicit_raster_null(self):
        expected = dict(version=2, policy="center1-ev0-v1",
                        reference=dict(algorithm="path-center", samples=1, seed_state="applied", seed=1),
                        destination=dict(algorithm="urp-center", samples=1, seed_state="inapplicable", seed=None))
        for tick in (0, 66):
            capture = shot(tick)
            report = visual.sampler_evidence(capture)
            self.assertEqual(capture, shot(tick))
            self.assertEqual(report, expected)
            visual.validate_sampler_evidence(json.loads(json.dumps(report)))
            # Consumer edits must not affect the transaction, policy or next shot.
            report["destination"]["seed"] = 1
            self.assertIsNone(capture["receiver"]["seed"])
            with self.assertRaises(ValueError):
                visual.validate_sampler_evidence(report)

    def test_missing_is_never_inapplicable_and_either_side_can_drift(self):
        for role in ("sender", "receiver"):
            for field in ("seed", "algorithm", "samples", "scene", "eye", "policy"):
                capture = shot(66)
                del capture[role][field]
                with self.subTest(role=role, missing=field), self.assertRaises(ValueError):
                    visual.sampler_evidence(capture)
            changes = dict(seed=[True, 1.0, "1", 0, None if role == "sender" else 1],
                           algorithm=["urp-center" if role == "sender" else "path-center"],
                           samples=[True, 1.0, 2], scene=["mixed"], eye=["Left"], policy=["unknown"])
            for field, values in changes.items():
                for value in values:
                    capture = shot(0)
                    capture[role][field] = value
                    with self.subTest(role=role, field=field, value=value), self.assertRaises(ValueError):
                        visual.sampler_evidence(capture)

    def test_no_unknown_claims_or_false_equivalences_survive_replay(self):
        for side, field, values in (
                (None, "version", (1, 2.0, "2")), (None, "locked", (True,)),
                ("reference", "seed_state", ("unknown", "inapplicable")),
                ("destination", "seed_state", ("unknown", "applied")),
                ("destination", "seed", (0, False, 1, "null")),
                ("reference", "seed", (None, True, 1.0)),
                ("destination", "samples", (True, 1.0)),
                ("reference", "algorithm", ("urp-center",))):
            for value in values:
                report = visual.sampler_evidence(shot(0))
                (report[side] if side else report)[field] = value
                with self.subTest(side=side, field=field, value=value), self.assertRaises(ValueError):
                    visual.validate_sampler_evidence(report)
        report = visual.sampler_evidence(shot(66))
        del report["destination"]["seed"]
        with self.assertRaises(ValueError):
            visual.validate_sampler_evidence(report)

    def test_legacy_pair_still_requires_the_same_numeric_seed_on_both_outputs(self):
        fixture = test_visual.VisualAcceptance()
        self.addCleanup(fixture.doCleanups)
        fixture.setUp()
        fixture.images()
        self.assertEqual(fixture.result()["status"], "review")
        for entry in (fixture.pair, fixture.dest, fixture.dest["Display"]):
            entry["sampler"] = visual.sampler_evidence(shot(0))
            self.assertEqual(fixture.result()["status"], "blocked")
            del entry["sampler"]
        for seed in (None, 8):
            for output in ("Display", "Linear"):
                fixture.dest[output]["seed"] = seed
            with self.subTest(seed=seed):
                self.assertEqual(fixture.result()["status"], "blocked")


if __name__ == "__main__":
    unittest.main()
