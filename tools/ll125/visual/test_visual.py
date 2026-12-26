"""Run with py -B tools/ll125/visual/test_visual.py."""
import hashlib
import json
import struct
import tempfile
import unittest
from pathlib import Path

import visual


class VisualAcceptance(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory(dir=Path(__file__).parent)
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        self.folder = self.root / "mansion/UnityUrp/Mono"
        self.folder.mkdir(parents=True)
        self.pair = dict(locked=True, calibrated=True, route="preview",
                         exceptions=["native-bake-unavailable"],
                         probes=dict(lit=[[0, 0]], shadow=[[1, 0]], sky=[[2, 0]],
                                     neutral=[[3, 0]], color=[[4, 0]]))
        for side, profile in (("reference", "Blendity"), ("destination", "UnityUrp")):
            entry = dict(materials=["brick", "wood"], landmarks={"door": [40, 50]})
            self.pair[side] = entry
            for output in ("Linear", "Display"):
                linear = output == "Linear"
                entry[output] = dict(
                    version=1, profile=profile, build=side, hardware="gpu1", scene="mansion",
                    revision="rev1", camera="door", pose="pose1", frame=42, time_us=1750000,
                    seed=7, width=1920, height=1080, crop=[0, 0, 1920, 1080], eye="Mono",
                    projection="Perspective", near_m=.1, far_m=1000, lens=50, sensor_mm=36,
                    pixel_aspect=1, shift_x=0, shift_y=0, output=output, exposure_ev=0,
                    color_space="Rec709" if linear else "sRGB",
                    view="identity" if linear else "standard", filters=["bloom-v1"],
                    quality="high", jitter="off", denoise="off")
        self.dest = self.pair["destination"]

    def frame(self, side, output, prefix):
        path = self.folder / f"{side}.{output}.rgb"
        with path.open("wb") as stream:
            stream.write(prefix)
            stream.truncate(1920 * 1080 * (12 if output == "Linear" else 3))
        self.pair[side][output]["image"] = hashlib.sha256(path.read_bytes()).hexdigest()

    def images(self):
        for side in ("reference", "destination"):
            self.frame(side, "Linear", struct.pack("<6f", *([2]*3 + [.5]*3)))
            self.frame(side, "Display", bytes([128]*15))

    def result(self):
        (self.folder / "pair.json").write_text(json.dumps(self.pair), encoding="utf8")
        return next(r for r in visual.matrix(self.root)
                    if (r["scene"], r["profile"]) == ("mansion", "UnityUrp"))["eyes"]["Mono"]

    def test_matrix(self):
        rows = list(visual.matrix(self.root))
        self.assertEqual(len(rows), 110)
        self.assertEqual(len({(r["scene"], r["profile"]) for r in rows}), 110)
        self.assertEqual(len({r["profile"] for r in rows}), 11)
        for row in rows:
            self.assertEqual(row["status"], "blocked")
            self.assertEqual(set(row["eyes"]), {"Left", "Right"} if row["scene"] == "vr" else {"Mono"})

    def test_review_and_recovery(self):
        self.images()
        self.dest["landmarks"]["door"] = [40, 51]
        baseline = self.result()
        self.assertEqual(baseline["status"], "review", baseline)
        self.assertEqual(baseline["failures"], [])
        self.assertEqual(baseline["route"], "preview")
        self.assertEqual(baseline["exceptions"], self.pair["exceptions"])
        path = self.folder / "destination.Display.rgb"
        data = path.read_bytes()
        path.write_bytes(b"x" + data[1:])
        self.assertEqual(self.result()["status"], "blocked")
        path.unlink()
        self.assertEqual(self.result()["status"], "blocked")
        path.write_bytes(data)
        self.assertEqual(self.result(), baseline)

    def test_diagnostic_sampler_cannot_lock_a_v1_pair(self):
        self.images()
        for entry in (self.pair, self.dest, self.dest["Display"]):
            for field, value in (("sampler", {"version": 2}), ("seed_state", "inapplicable")):
                entry[field] = value
                self.assertEqual(self.result()["status"], "blocked")
                del entry[field]
        for value in (None, 0, True):
            for output in ("Linear", "Display"):
                self.dest[output]["seed"] = value
            self.assertEqual(self.result()["status"], "blocked")

    def test_duplicate_seed_cannot_hide_a_v1_conflict(self):
        self.images()
        raw = json.dumps(self.pair).replace('"seed": 7', '"seed": null, "seed": 7', 1)
        (self.folder / "pair.json").write_text(raw, encoding="utf8")
        with self.assertRaisesRegex(ValueError, "duplicate capture field"):
            visual.compare(self.folder, "mansion", "UnityUrp", "Mono")

    def test_capture_mismatch(self):
        self.images()
        for key, value in dict(frame=43, revision="rev2", pose="pose2", eye="Left",
                               exposure_ev=1, filters=[], view="film").items():
            with self.subTest(key=key):
                m = self.dest["Display"]
                old, m[key] = m[key], value
                self.assertEqual(self.result()["status"], "blocked")
                m[key] = old

    def test_invalid_matched_metadata(self):
        self.images()
        for key, value in dict(camera="bad id", filters=["fx"]*33).items():
            with self.subTest(key=key):
                entries = [self.pair[s][o] for s in ("reference", "destination")
                           for o in ("Linear", "Display")]
                old = entries[0][key]
                for m in entries:
                    m[key] = value
                result = self.result()
                for m in entries:
                    m[key] = old
                self.assertEqual(result["status"], "blocked", result)

    def test_linear_only(self):
        self.images()
        for lit, shade, defect in [(4, 1, "exposure"), (2, 2, "shadow")]:
            self.frame("destination", "Linear", struct.pack("<6f", *([lit]*3 + [shade]*3)))
            result = self.result()
            self.assertEqual(result["status"], "failed")
            self.assertEqual(result["failures"], [defect])

    def test_display_only_and_artistic_review(self):
        self.images()
        for i, name in enumerate(("sky", "neutral", "color"), start=2):
            data = bytearray([128]*15)
            data[i*3] = 255
            self.frame("destination", "Display", data)
            self.assertEqual(self.result()["failures"], [name])
        self.pair["calibrated"] = False
        self.assertEqual(self.result()["status"], "review")

    def test_stereo_run(self):
        def stage(eye, pose, frame):
            self.folder = self.root / "vr" / "UnityUrp" / eye
            self.folder.mkdir(parents=True, exist_ok=True)
            for side in ("reference", "destination"):
                for output in ("Linear", "Display"):
                    self.pair[side][output].update(scene="vr", eye=eye, pose=pose, frame=frame)
            if not (self.folder / "pair.json").exists():
                self.images()
            (self.folder / "pair.json").write_text(json.dumps(self.pair), encoding="utf8")

        stage("Left", "pose1", 42)
        for pose, frame, expected in [("pose1", 42, "blocked"), ("pose2", 43, "blocked"),
                                      ("pose2", 42, "review")]:
            stage("Right", pose, frame)
            row = next(r for r in visual.matrix(self.root)
                       if (r["scene"], r["profile"]) == ("vr", "UnityUrp"))
            self.assertEqual(row["status"], expected, row)

    def test_partial_export(self):
        self.images()
        del self.dest["Linear"]
        self.assertEqual(self.result()["status"], "blocked")
        del self.pair["reference"]["Linear"]
        partial = self.result()
        self.assertEqual(partial["status"], "blocked")
        self.assertIn("color", partial["metrics"])
        self.assertNotIn("exposure", partial["metrics"])

    def test_material_and_alignment(self):
        self.images()
        self.dest["materials"].remove("brick")
        self.dest["landmarks"]["door"] = [41, 51]
        result = self.result()
        self.assertEqual(result["missing"], ["brick"])
        self.assertCountEqual(result["failures"], ["landmark_px", "missing_material"])

    def test_ciede2000(self):
        # Sharma, Wu and Dalal supplementary CIEDE2000 test pairs 1 and 7.
        for a, b, expected in [((50, 2.6772, -79.7751), (50, 0, -82.7485), 2.0425),
                               ((50, 0, 0), (50, -1, 2), 2.3669)]:
            self.assertAlmostEqual(visual.delta_e(a, b), expected, places=4)
            self.assertAlmostEqual(visual.delta_e(b, a), expected, places=4)


if __name__ == "__main__":
    unittest.main()
