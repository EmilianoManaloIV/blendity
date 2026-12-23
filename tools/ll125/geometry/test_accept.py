"""CPU controls only. No editor evidence is generated here."""
import json
import unittest

import accept


class Acceptance(unittest.TestCase):
    def setUp(self):
        self.states = accept.fixture()
        self.report = dict(engine="Unity", revision="a" * 40, states=self.states)

    def test_round_trip(self):
        for engine in accept.ENGINES:
            self.report["engine"] = engine
            self.assertEqual(accept.failures(json.loads(json.dumps(self.report))), [])

    def test_godot_axis_readback(self):
        panel = self.states["baseline"]["panel"]
        panel["normals"][0][0] = 1.5259254723787308e-5
        panel["tangents"][4][2] = -4.57784626632929e-5
        godot = dict(self.report, engine="Godot")
        self.assertEqual(accept.failures(godot), [])
        self.assertEqual(len(accept.failures(self.report)), 2)
        panel["normals"][0][0] = 4.7e-5
        panel["tangents"][4][3] += 2e-5
        panel["positions"][0][0] = 2e-5
        panel["tangents"][0][0] = 0
        self.assertEqual(len(accept.failures(godot)), 4)

    def test_defects(self):
        for stage, path, value in [
            ("baseline", "panel.normals.1.2", -1),
            ("baseline", "panel.tangents.5.3", 1),
            ("baseline", "panel.slots.1", 0),
            ("baseline", "panel.uv0.3.0", 0),
            ("baseline", "panel.uv2.2.1", .625),
            ("baseline", "paint.metallic", .2),
            ("baseline", "paint.seamB", 0),
            ("interrupted", "a.world.0.3", 1),
            ("edited", "modifierBounds.1.0", 2),
            ("edited", "lod.level", 0),
            ("edited", "skin.weights.1", [1, 0]),
            ("edited", "skin.posed.1.2", 0),
            ("edited", "b.materials.1", "trim"),
            ("edited", "b.localRoughness", .4),
            ("reopened", "b.localRoughness", .4),
            ("edited", "sharedMesh", 1),
            ("reopened", "calibration.uv2", [3, 4, 1, 2]),
            ("reopened", "b.world.0.3", float("nan")),
        ]:
            with self.subTest(path=path):
                states = accept.fixture()
                node = states[stage]
                keys = [int(k) if k.isdigit() else k for k in path.split(".")]
                for key in keys[:-1]:
                    node = node[key]
                node[keys[-1]] = value
                errors = accept.failures(dict(self.report, states=states))
                self.assertTrue(errors)
                self.assertIn(f"states.{stage}.{keys[0]}", errors[0])

    def test_missing_or_ambiguous(self):
        del self.states["reopened"]
        self.assertIn("states.reopened missing", accept.failures(self.report))
        with self.assertRaises(ValueError):
            json.loads('{"a":1,"a":2}', object_pairs_hook=accept.unique)
        for invalid in [None, {}, dict(self.report, states=accept.fixture(), revision="HEAD"),
                        dict(self.report, states=accept.fixture(), engine="Unknown")]:
            self.assertTrue(accept.failures(invalid))


if __name__ == "__main__":
    unittest.main()
