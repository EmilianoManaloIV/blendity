import unittest

import calibrate as c


class CalibrationTests(unittest.TestCase):
    def test_targets_match_and_restore(self):
        original = c.scene()
        self.assertEqual(c.failures(c.sample(original)), [])
        for defect, probe in [("flip_uv", "uv2"), ("double_sun", "sun"),
                              ("wrong_space", "swatches"), ("off_axis", "camera")]:
            with self.subTest(defect=defect):
                self.assertEqual(c.failures(c.sample(c.scene(defect))), [probe])
                self.assertEqual(c.scene(), original)
                self.assertEqual(c.failures(c.sample(c.scene())), [])

    def test_primary_channel_cannot_substitute_for_uv2(self):
        data = c.scene()
        data["uv2"]["corners"] = data["uv2"]["primary_uv"]
        observed = c.sample(data)
        self.assertEqual(observed["uv2"], [2, 1, 4, 3])
        self.assertEqual(c.failures(observed), ["uv2"])

    def test_capture_shape_and_numbers(self):
        clean = c.sample(c.scene())
        for bad in ([], [0.5, 0.5], ["0.5"], [float("nan")], [float("inf")], None):
            self.assertEqual(c.failures(dict(clean, sun=bad)), ["sun"])
        self.assertEqual(c.failures(dict(clean, extra=[])), ["extra"])
        del clean["sun"]
        self.assertEqual(c.failures(clean), ["sun"])
        with self.assertRaises(ValueError):
            c.unique_object([("sun", []), ("sun", [0.5])])

    def test_other_targets_respond_to_input_changes(self):
        data = c.scene()
        data["reflection"]["normal"][0] *= -1
        data["point"]["distances_m"][0] *= 2
        data["alpha"]["coverage"].reverse()
        data["surface"]["roughness"].reverse()
        data["surface"]["metallic"].reverse()
        self.assertEqual(c.failures(c.sample(data)), [
            "alpha", "metallic", "mirror_rgb", "point", "reflection", "roughness_squared"])


if __name__ == "__main__":
    unittest.main()
