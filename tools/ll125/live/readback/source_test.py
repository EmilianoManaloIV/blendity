# SPDX-License-Identifier: GPL-2.0-or-later
"""Synthetic CPU contract tests only. No live evidence is produced."""
import hashlib
import itertools
import json
from pathlib import Path
import tempfile
import unittest

import source


TIMES = dict(initial=10, changed=20, down=30, isolated=40, up=50,
             rejoined=60, deleted=70, end=80)


def sample(stage):
    m = dict(x=1, rgb=[.8, .2, .1], intensity=2, fov=55, group_id="1",
             enabled=True, box_id="12", victim_id="13", uv2=[],
             positions=[list(p) for p in itertools.product((-.5, .5), repeat=3)])
    if stage != "initial":
        m.update(x=2 if stage == "changed" else 3, rgb=[.1, .2, .8],
                 intensity=4, fov=65, enabled=False)
    if stage == "deleted":
        m["victim_id"] = None
    return dict(stage=stage, ms=TIMES[stage]+1, measurements=m,
                light_id="14", camera_id="15", delete_target="13")


class SourceTest(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory(dir=Path(__file__).parent)
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        self.paths = {}
        stages = ("initial", "changed", "isolated", "rejoined", "deleted")
        for index, stage in enumerate(stages, 1):
            path = self.paths[stage] = self.root / f"source{index}.json"
            path.write_text(json.dumps(sample(stage)), encoding="utf-8")

    def test_receiver_digest_survives_vertex_splits_and_axis_conversion(self):
        states = source.source_states(self.root, TIMES)
        self.assertEqual(set(states), {"initial", "changed", "isolated"})
        receiver = dict(x=1.00001, intensity=2, enabled=True, fov=55, box_id="12",
                        victim_id="13", group_id="1", rgb=[.80001, .2, .1], uv2=[],
                        positions=[[x, y, z] for x in (.5, -.5) for y in (.5, -.5)
                                   for z in (-.5, .5)] * 3)
        actual = source.state(receiver)
        self.assertEqual(states["initial"], actual)
        self.assertEqual(actual["uv2"], hashlib.sha256(b"[]").hexdigest())
        receiver["uv2"] = [[1, .5], [0, .25], [1, .5]]
        self.assertEqual(source.state(receiver)["uv2"],
                         hashlib.sha256(b"[[0,250],[1000,500]]").hexdigest())
        receiver["positions"][0][1] += .01
        receiver["positions"] = receiver["positions"][:8]
        self.assertNotEqual(actual["mesh"], source.state(receiver)["mesh"])

    def test_unknown_or_malformed_fields_block(self):
        m = sample("initial")["measurements"]
        for key in m:
            incomplete = m.copy()
            del incomplete[key]
            with self.subTest(key=key), self.assertRaises((KeyError, ValueError)):
                source.state(incomplete)
        for change in (dict(x=-1), dict(enabled=1), dict(victim_id="12"),
                       dict(box_id="01"), dict(group_id=str(2**64)), dict(uv2=None),
                       dict(positions=[]), dict(uv2=[[0]]), dict(fov=float("nan")),
                       dict(intensity=True), dict(rgb=[0, 1, float("inf")])):
            with self.subTest(change=change), self.assertRaises(ValueError):
                source.state(dict(m, **change))

    def test_drift_and_premature_deletion_block_until_repaired(self):
        original = source.source_states(self.root, TIMES)
        for stage, change in (("initial", dict(enabled=False)), ("changed", dict(x=1)),
                              ("isolated", dict(x=2)), ("isolated", dict(group_id="2")),
                              ("rejoined", dict(victim_id=None)), ("rejoined", dict(fov=64)),
                              ("deleted", dict(victim_id="13")), ("deleted", dict(box_id="22")),
                              ("deleted", dict(uv2=[[.3, .4]]))):
            row = sample(stage)
            row["measurements"].update(change)
            path = self.paths[stage]
            path.write_text(json.dumps(row), encoding="utf-8")
            with self.subTest(stage=stage, change=change), self.assertRaises(ValueError):
                source.source_states(self.root, TIMES)
            path.write_text(json.dumps(sample(stage)), encoding="utf-8")
        self.assertEqual(source.source_states(self.root, TIMES), original)

    def test_reconnect_requires_its_own_timely_snapshot(self):
        path = self.paths["rejoined"]
        row = sample("rejoined")
        for change in (dict(stage="isolated"), dict(ms=59), dict(ms=70),
                       dict(light_id="15"), dict(camera_id="99")):
            path.write_text(json.dumps(dict(row, **change)), encoding="utf-8")
            with self.subTest(change=change), self.assertRaises(ValueError):
                source.source_states(self.root, TIMES)
        path.unlink()
        with self.assertRaises(FileNotFoundError):
            source.source_states(self.root, TIMES)


if __name__ == "__main__":
    unittest.main()
