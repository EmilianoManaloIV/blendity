# SPDX-License-Identifier: GPL-2.0-or-later
"""Small CPU controls for gallery job staging and the partial evidence inventory."""
import json
import math
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import capture
import inventory
import stage_jobs as jobs

SHA = "a"*40
DEFAULTS = dict(verticalFov=60, exposureEV=0, resolution=[1920, 1080])


class Jobs(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.gallery = self.root / "gallery"
        self.gallery.mkdir()
        source = self.gallery / "mansion.scene"
        source.write_bytes(b'blendity_scene 1\nobject 10 0 "Door" 1\nend\n')
        shot = dict(tick=0, xyz=[2, 2.3, 3.8], target=[2, 2, 2])
        record = dict(id="mansion", version=1, hz=60, camera=DEFAULTS, captures=[shot],
                      setup=["light"], edits=[], sha256=jobs.verify.digest(source))
        (self.gallery / "mansion.json").write_text(json.dumps(record), encoding="utf8")

    @patch.object(capture, "launch")
    def test_urp_reference_is_one_cpu_job(self, launch):
        shot = dict(tick=66)
        sheet = capture.template("mansion", "UnityUrp", "Mono", SHA, {}, shot)
        for side in ("reference", "destination"):
            for output in ("Linear", "Display"):
                self.assertNotIn("time_us", sheet[side][output])
        capture.reference("app", self.root / "scene", self.root, True, "a"*32, -1)
        args, _, _, nonce = launch.call_args.args
        self.assertEqual(nonce, "a"*32)
        self.assertEqual(args.count("render wait"), 1)
        for command in ("device cpu", "set Render.Exposure -1", "set Render.RenderEngine Path"):
            self.assertLess(args.index(command), args.index("render wait"))
        self.assertEqual(args[-3:], ["saverender " + str(self.root / "reference.png"),
                                     "--cmd", "saverender " + str(self.root / "reference.exr")])

    def test_aim_and_stereo(self):
        shot = dict(xyz=[0, 0, 0], target=[3, -4, -12], lens_mm=50)
        cam = jobs.camera(shot, DEFAULTS)
        x, y, z, w = cam["quaternion"]
        forward = [2*(x*z+y*w), 2*(y*z-x*w), 1-2*(x*x+y*y)]
        for actual, target in zip(forward, shot["target"]):
            self.assertAlmostEqual(actual, target/13)
        self.assertAlmostEqual(cam["vertical_fov_deg"], math.degrees(2*math.atan(.2025)))
        shot = dict(xyz=[4, 1.6, 2], target=[14, 1.6, 2], horizontal_fov_deg=65, near_m=.03)
        left, right = [jobs.camera(dict(shot, eye_offset_local_x_m=d), DEFAULTS)
                       for d in (-.032, .032)]
        self.assertEqual(left["quaternion"], right["quaternion"])
        self.assertAlmostEqual(left["position"][2] - right["position"][2], .064)
        self.assertAlmostEqual(left["vertical_fov_deg"], 39.43048686)
        self.assertEqual(left["near_m"], .03)
        for bad in (dict(near_m=-1), dict(lens_mm=0), dict(horizontal_fov_deg=180)):
            with self.assertRaises(ValueError):
                jobs.camera(dict(shot, **bad), DEFAULTS)

    @patch.object(jobs.visual, "SCENES", ["vr"])
    @patch.object(jobs, "package_files", return_value={})
    def test_control_identity(self, _files):
        source = (self.gallery / "mansion.scene").read_bytes()
        (self.gallery / "vr.scene").write_bytes(source)
        plan = jobs.verify.read(self.gallery / "mansion.json")
        plan.update(id="vr", captures=[dict(plan["captures"][0], tick=120, eye=e, near_m=.2)
                                       for e in ("left", "right")])
        (self.gallery / "vr.json").write_text(json.dumps(plan), encoding="utf8")
        root = self.root / "vrjobs"
        jobs.stage(self.root, SHA, self.gallery, root, False)
        for job in jobs.verify.read(root / "jobs.json")["jobs"]:
            main, control = root / job["staged"], root / job["control"]
            self.assertNotEqual(main.name, control.name)
            for path, near in ((main, .2), (control, .03)):
                text = path.read_text(encoding="utf8")
                self.assertIn(f'"{path.stem}" 1', text)
                self.assertIn(f"  Near {near}\n", text)

    @patch.object(jobs.visual, "SCENES", ["mansion"])
    @patch.object(jobs, "package_files", return_value={})
    def test_revalidate(self, _files):
        root = self.root / "stage"
        args = (self.root, SHA, self.gallery, root)
        jobs.stage(*args, False)
        jobs.stage(*args, True)
        sheet = next(root.rglob("sheet.json"))
        raw = sheet.read_bytes()
        self.assertFalse(json.loads(raw)["locked"])
        sheet.write_bytes(raw.replace(b'"locked": false', b'"locked": true'))
        with self.assertRaises(ValueError):
            jobs.stage(*args, True)
        sheet.write_bytes(raw)
        with self.assertRaises(ValueError):
            jobs.stage(self.root, "b"*40, self.gallery, root, True)
        sheet.unlink()
        with self.assertRaises((OSError, ValueError)):
            jobs.stage(*args, True)

    @patch.object(inventory.visual, "SCENES", ["mansion"])
    @patch.object(inventory, "package_files", return_value={})
    @patch.object(inventory.subprocess, "run")
    def test_partial(self, audit, _files):
        def report():
            return inventory.inventory(self.root, SHA, self.gallery, self.root, SHA)

        self.assertEqual(report()["counts"]["pending"], 1)
        folder = self.root / "run/mansion"
        folder.mkdir(parents=True)
        data = dict(scene="mansion", revision=SHA, events=dict(unity=[], blender=[]))
        (folder / "partial.json").write_text(json.dumps(data), encoding="utf8")
        audit.return_value.returncode = 0
        audit.return_value.stderr = ""
        cases = {}
        for app in inventory.verify.APPS:
            (folder / (app + ".command.json")).write_text('["--headless"]', encoding="utf8")
            cases[app] = dict(inspections=4 if app == "blender" else 5, receipts={})
        audit.return_value.stdout = json.dumps(dict(cases=dict(mansion=cases)))
        result = report()
        self.assertEqual(result["counts"], {"partial": 1, "inspections": 19})
        self.assertFalse(result["visual_credit"])
        audit.return_value.returncode = 1
        self.assertEqual(report()["counts"], {"blocked": 1})


if __name__ == "__main__":
    unittest.main()
