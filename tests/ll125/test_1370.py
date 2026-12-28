# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline checks for the scope of independent frozen Mansion observations."""
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools/ll125/visual"))
import frozen


class FrozenObservationChecks(unittest.TestCase):
    def test_independent_measurements_for_the_single_applied_mansion_material(self):
        # 1367 ObserveOwner requires both renderers' single shared slot to be 1.
        frame = dict(applied=dict(materialKey=1), transaction=dict(
            sender=dict(seed=1), receiver=dict(seed=None)))
        joined, card = "a"*40, "b"*64
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)

            def observe(**changes):
                for side, role in (("reference", "sender"), ("destination", "receiver")):
                    data = dict(version=1, joined=joined, card=card, observer=role,
                                receipt=frame["transaction"][role], materials=["1"], overrides=[],
                                landmarks={"window": [45, 12]},
                                probes={k: [[i, 0]] for i, k in enumerate(frozen.visual.GROUPS)})
                    if role == "receiver":
                        data.update(changes)
                    (folder / (side + ".observed.json")).write_text(json.dumps(data), encoding="utf8")
                return frozen.observations(folder, frame, joined, card)

            observe()
            for mutation in (dict(observer="sender"), dict(materials=["1", "invented"]),
                             dict(receipt=frame["transaction"]["sender"]), dict(overrides=["wall"]),
                             dict(joined="c"*40), dict(card="d"*64)):
                with self.subTest(mutation=mutation), self.assertRaises(ValueError):
                    observe(**mutation)


if __name__ == "__main__":
    unittest.main()
