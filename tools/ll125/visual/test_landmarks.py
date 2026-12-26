# SPDX-License-Identifier: GPL-2.0-or-later
"""Independent CPU fixtures. Synthetic edges never establish landmark identity."""
import hashlib
import json
from pathlib import Path
import struct
import tempfile
import unittest
from unittest.mock import patch

import landmarks as lm


def camera(unity):
    # Translate x by -1 and y by +1, double x, divide by homogeneous w=2.
    if unity:
        view = dict(e00=1, e01=0, e02=0, e03=-1, e10=0, e11=1, e12=0, e13=1,
                    e20=0, e21=0, e22=1, e23=0, e30=0, e31=0, e32=0, e33=1)
        return dict(worldToCamera=view, projection=dict(view, e00=2, e03=0, e13=0, e33=2))
    return dict(view_matrix=[1,0,0,0, 0,1,0,0, 0,0,1,0, -1,1,0,1],
                projection_matrix=[2,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,2])


def image(edge, axis=0, level=1., stop=64):
    return b"".join(struct.pack("<fff", 0, level if edge <= (x,y)[axis] < stop else 0, 0)
                    for y in range(64) for x in range(64))


class Landmarks(unittest.TestCase):
    def test_both_conventions_map_to_top_left_grid_and_clip_depth(self):
        for unity in (True, False):
            cam = camera(unity)
            self.assertEqual(lm.project(cam, (1.5, 0, 1), unity), [1440, 270])
            for point in ((2, 0, 1), (1, -4, 1), (1, 0, 3)):
                self.assertIsNone(lm.project(cam, point, unity))
            self.assertEqual(lm.project(cam, (1, 0, -1), unity), [960, 270] if unity else None)
            cam["projection" if unity else "projection_matrix"]["e33" if unity else 15] = 0
            self.assertIsNone(lm.project(cam, (1, 0, 0), unity))
            with self.assertRaises(ValueError):
                lm.project(cam, (float("nan"), 0, 0), unity)

    def setUp(self):
        self.frame = dict(source=dict(camera=camera(False)), unity=dict(linear=dict(camera=camera(True))))

    @patch.multiple(lm, WIDTH=64, HEIGHT=64)
    def test_missing_weak_ambiguous_and_clipped_have_no_boundary(self):
        for raw, point in ((image(64), [32,32]), (image(32, level=.001), [32,32]),
                           (image(30, stop=34), [32,32]), (image(40), [32,32]),
                           (image(4), [4,32]), (image(32), None)):
            result = lm.observe(raw, point, 0)
            self.assertIn("reason", result)
            self.assertNotIn("boundary", result)
        for raw in (b"", image(32, level=float("nan"))):
            with self.assertRaises(ValueError):
                lm.observe(raw, [32,32], 0)

    @patch.multiple(lm, WIDTH=64, HEIGHT=64)
    def test_one_pixel_limit_checks_each_residual_and_pair_on_both_axes(self):
        for axis in (0, 1):
            with patch.object(lm, "EDGES", {"test": ((1,-1,1), axis)}):
                for a, b, status in ((32,33,"candidate"), (31,33,"displaced"), (35,35,"displaced"),
                                     (32,64,"unobserved"), (64,32,"unobserved")):
                    images = dict(reference=image(a, axis), destination=image(b, axis))
                    row = lm.measure(self.frame, images)["test"]
                    self.assertEqual(row["status"], status)
                    if status != "unobserved":
                        self.assertEqual(row["delta_px"], abs(a-b))
                        self.assertEqual(row["destination"]["residual"], b-32)

    def test_interrupted_pilot_never_reaches_measurement(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            folder = root / "run" / "66"
            folder.mkdir(parents=True)
            (folder / "receiver.abort").touch()
            with self.assertRaisesRegex(ValueError, "aborted pilot"):
                lm.replay(root, root, "a"*40, "b"*64, "c"*64)

    @patch.multiple(lm, WIDTH=64, HEIGHT=64, EDGES={"test": ((1,-1,1), 0)})
    def test_replay_binds_both_ticks_and_remains_blocked(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            args = (root, root, "a"*40, "b"*64, "c"*64)
            plan = root / "mansion.json"
            plan.write_text('{"probes":[{"observe":"trigger","xyz":[2,0,1]}]}', encoding="utf8")
            digest = lm.frozen.digest(plan)
            raw = image(32)
            frames = []
            for tick, boundary in ((0,32), (66,35)):
                folder = root / "run" / str(tick)
                folder.mkdir(parents=True)
                target = folder / "receiver.linear.rgb"
                target.write_bytes(image(boundary))
                hashes = {"reference.Linear.rgb": hashlib.sha256(raw).hexdigest(),
                          "destination.Linear.rgb": lm.frozen.digest(target)}
                frames.append(dict(self.frame, decoded=hashes))
            saved = root / "diagnostic.json"
            saved.write_text(json.dumps(dict(inputs=dict(json=digest), frames=frames)), encoding="utf8")
            identity = dict(files={"diagnostic.json": lm.frozen.digest(saved)}, originals={})
            proof = dict(identity=identity, challenge="challenge")
            with patch.object(lm, "PLAN", digest), patch.object(lm.look_proof, "replay", return_value=proof) as audit, \
                    patch.object(lm.frozen.collect, "exr", return_value=raw) as exr, \
                    patch.object(lm.frozen, "receipts", return_value={}) as receipts:
                result = lm.replay(*args, negatives=True)
                audit.assert_called_once_with(*args)
                self.assertEqual(result["status"], "blocked")
                self.assertEqual([(f["tick"], f["edges"]["test"]["status"]) for f in result["frames"]],
                                 [(0,"candidate"), (66,"displaced")])
                for frame in result["frames"]:
                    self.assertEqual(frame["blank_and_shift_checked"], ["test"])
                    self.assertIsNone(frame["trigger_projections_only"]["trigger"]["destination"])
                receipts.return_value = {"changed": True}
                with self.assertRaisesRegex(ValueError, "changed evidence"):
                    lm.replay(*args)
                exr.return_value = image(31)
                with self.assertRaisesRegex(ValueError, "changed linear capture"):
                    lm.replay(*args)
                exr.return_value = raw
                target.write_bytes(raw)
                with self.assertRaisesRegex(ValueError, "changed linear capture"):
                    lm.replay(*args)
                saved.write_text(saved.read_text() + " ", encoding="utf8")
                with self.assertRaisesRegex(ValueError, "wrong pilot"):
                    lm.replay(*args)


if __name__ == "__main__":
    unittest.main()
