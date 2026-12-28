# SPDX-License-Identifier: GPL-2.0-or-later
"""Rejection controls only. No native success can be inferred from this suite."""

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import checks
import run


class TrialRejections(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.root = Path(temp.name) / "trial"
        run.prepare(cls.root)
        cls.manifest = run.smoke.read(cls.root / "source/room.json")

    def test_existing_trial_cannot_be_reused(self):
        with self.assertRaises(FileExistsError):
            run.prepare(self.root)

    def test_unwitnessed_trial_has_no_receipt(self):
        with self.assertRaises(FileNotFoundError) as failure:
            run.verify(self.root, Path(__file__), Path(__file__))
        self.assertEqual(Path(failure.exception.filename), self.root / "receipt.json")

    def test_sender_replay_cannot_reuse_pid(self):
        root = self.root.parent / "replay"
        run.prepare(root)
        request = dict(sender=112, port=4321, run="replay")
        for name in ("ready", "run"):
            (root / name).write_text("replay")
        for i in range(2):
            run.smoke.publish(root / f"connect{i}.json", request)
        for i in range(3):
            run.smoke.publish(root / f"{i}.json", {})
        script = Path(__file__)
        receipt = dict(inputs=run.inputs(root, script, script), captures=run.captures(root),
                       run="replay", pid=115, connections=[request, request])
        run.smoke.publish(root / "receipt.json", receipt)
        with self.assertRaisesRegex(ValueError, "process history"):
            run.verify(root, script, script)
        (root / "2.json").write_text("changed")
        with self.assertRaisesRegex(ValueError, "stale"):
            run.verify(root, script, script)

    def test_ceiling_cannot_show_wall_albedo_or_remain_missing(self):
        wall = self.manifest["images"][next(m["maps"]["Base_Map"] for m in
            self.manifest["materials"].values() if m["name"] == "Room Walls")]
        images = {"Base_Map": dict(size=[wall["width"], wall["height"]],
                                   pixels=wall["pixels_rgb"][::-1])}
        for stage, maps in ((0, images), (1, {}), (1, images), (2, {})):
            with self.subTest(stage=stage, missing=not maps), self.assertRaisesRegex(ValueError, "Office Ceiling"):
                checks.check_maps(self.manifest, "Office Ceiling", maps, stage)


class NativeRejections(unittest.TestCase):
    def test_no_second_gamma_conversion(self):
        self.assertEqual(checks.png_byte(70 / 255), 70)

    def test_duplicate_wall_image_with_identical_pixels(self):
        walls = {name: dict(texture=i, pixels=[[70]]) for i, name in
                 enumerate(("Base_Map", "Normal_Map", "Roughness_Map"), 1)}
        copy = {**walls, "Base_Map": dict(texture=4, pixels=[[70]])}
        with self.assertRaisesRegex(ValueError, "wall texture sharing"):
            checks.check_wall_keys(walls, copy)

    def test_unexpected_tagged_helper_and_missing_baked_stair(self):
        objects = {str(i): dict(parent=p) for i, p in
                   ((10, 0), (11, 10), (20, 0), (21, 20), (22, 21), (30, 0), (40, 0), (41, 0))}
        with self.assertRaisesRegex(ValueError, "inventory"):
            checks.check_inventory(objects, 2)
        objects.update({"23": dict(parent=21, name="Baked Staircase"), "42": dict(parent=10)})
        with self.assertRaisesRegex(ValueError, "inventory"):
            checks.check_inventory(objects, 2)

    def test_lost_secondary_layer_collapsed_or_corrupt_uv(self):
        uv = [[0, 0], [1, 0], [0, 1]]
        primary = {"UVMap": uv}
        with self.assertRaisesRegex(ValueError, "UV set"):
            checks.check_uv(primary, {**primary, "Blendity UV2": uv}, 3)
        for bad in ([[0, 0]] * 3, [*uv[:2], [0, float("nan")]], uv[:2]):
            with self.subTest(bad=bad), self.assertRaisesRegex(ValueError, "UVMap"):
                checks.check_uv({"UVMap": bad}, {"UVMap": bad}, 3)

    def test_ramp_cannot_use_stair_material_or_foreign_mesh(self):
        ramp = dict(binding="other", owner="ramp", left=-.5, right=.5, slots={"Stair Finish": {}})
        with self.assertRaisesRegex(ValueError, "ownership"):
            checks.check_mesh(ramp, "30", 2, {})
        ramp["binding"] = ramp["owner"]
        with self.assertRaisesRegex(ValueError, "surfaces"):
            checks.check_mesh(ramp, "30", 2, {})

    def test_incomplete_sync_and_missed_staircase(self):
        counts = dict(sync=1, mesh=3, material=7, texture=3)
        report = dict(counts=counts, objects={})
        with self.assertRaisesRegex(ValueError, "incomplete sync"):
            checks.check_stage(report, 0, {})
        counts["sync_end"] = 1
        with self.assertRaisesRegex(ValueError, "staircase phase"):
            checks.check_stage(report, 1, {})

    def test_stale_helper_and_duplicate_owner_after_delete(self):
        counts = dict(sync=1, sync_end=1, mesh=3, material=7, texture=3, delete=1)
        report = dict(counts=counts, objects={"10": {"uid": 1}, "20": {"uid": 1}},
                      instances=[1, 13], family=[12, 13])
        with self.assertRaisesRegex(ValueError, "stale helper"):
            checks.check_stage(report, 2, {})
        report["instances"] = [1]
        with self.assertRaisesRegex(ValueError, "duplicate owner"):
            checks.check_stage(report, 2, {})

    def test_reconnect_required_once_before_delete(self):
        reports = [dict(mirror="room", binding=dict(session=i, peer=i)) for i in (1, 2, 3)]
        with self.assertRaisesRegex(ValueError, "missing reconnect"):
            checks.check_history([reports[0], reports[0], reports[2]])
        with self.assertRaisesRegex(ValueError, "reconnected during delete"):
            checks.check_history(reports)
