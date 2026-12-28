# SPDX-License-Identifier: GPL-2.0-or-later
"""Synthetic bridge sidecars and gallery scheduling, without any engine."""
import hashlib
import json
import math
from pathlib import Path
import tempfile
import unittest

import collect


class Collection(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.png = self.root / "image.png"
        self.png.write_bytes(b"fixture")
        self.m = dict(width=1920, height=1080, near_m=.1, far_m=100, projection="Perspective",
                      lens=50, sensor_mm=36, exposure_ev=0, camera="door", quality="high",
                      hardware="gpu", build="test")
        self.pair = dict(destination=dict(Display=self.m), native_camera="door",
                         native_scene="room", route="preview", exceptions=[])

    def write(self, name, data):
        (self.root / name).write_text(json.dumps(data), encoding="utf8")

    def check(self, profile):
        collect.native(self.root, profile, "Mono", self.pair)

    def test_gallery(self):
        scene = self.root / "vr.scene"
        scene.write_bytes(b"stereo")
        shots = [dict(tick=30, eye=eye) for eye in ("left", "right")]
        plan = dict(id="vr", hz=60, version=1, camera={"resolution": [1920, 1080]},
                    sha256=collect.verify.digest(scene), captures=shots)
        self.write("vr.json", plan)
        self.assertEqual(set(collect.schedule(self.root, "vr")[1][30]), {"Left", "Right"})
        for bad in (shots[:1], shots + shots):
            self.write("vr.json", dict(plan, captures=bad))
            with self.assertRaises(ValueError):
                collect.schedule(self.root, "vr")
        self.write("vr.json", plan)
        scene.write_bytes(b"replaced")
        with self.assertRaises(ValueError):
            collect.schedule(self.root, "vr")

    def test_unity(self):
        self.m["profile"] = "UnityUrp"
        info = dict(self.m, scene="room", image="image.png", output="Display PNG",
                    near=.1, far=100, orthographic=False, aspect=16/9,
                    verticalFov=math.degrees(2*math.atan(.2025)))
        self.write("image.png.json", info)
        self.check("UnityUrp")
        self.write("image.png.json", dict(info, verticalFov=60))
        with self.assertRaises(ValueError):
            self.check("UnityUrp")

    def test_unreal(self):
        self.pair["unreal"] = dict(fog=1, bloom=.2, vignette=.4)
        report = ("preview v1\nrequest=UnrealLumen 1920 1080 0 0 1920 1080 50 36 0 1 0.2 0.4\n"
                  "camera=door\npose=origin\nnear_cm=10\nmanual=1 bias_ev=0 bloom=0.2 vignette=0.4\n"
                  "engine=5.8 gpu=gpu frame=5 fog_flag=1 motion_blur=off aa=off\n"
                  "png_sha1=" + hashlib.sha1(self.png.read_bytes()).hexdigest())
        (self.root / "image.txt").write_text(report, encoding="utf8")
        self.check("UnrealLumen")
        for old, new in (("0.2 0.4", "0.6 0.4"), ("bloom=0.2", "bloom=0.3"),
                         ("fog_flag=1", "fog_flag=0")):
            (self.root / "image.txt").write_text(report.replace(old, new), encoding="utf8")
            with self.assertRaises(ValueError):
                self.check("UnrealLumen")
        (self.root / "image.txt").write_text(report, encoding="utf8")
        self.png.write_bytes(b"replaced")
        with self.assertRaises(ValueError):
            self.check("UnrealLumen")

    def test_godot(self):
        self.m["profile"] = "GodotMobile"
        self.write("manifest.json", dict(self.m, image=collect.verify.digest(self.png)))
        self.check("GodotMobile")
        self.m["camera"] = "other"
        with self.assertRaises(ValueError):
            self.check("GodotMobile")

    def test_blender(self):
        data = {k: dict(self.m, profile="BlenderCycles", output=k) for k in ("Display", "Linear")}
        self.write("destination.json", data)
        self.check("BlenderCycles")
        self.assertEqual(self.pair["destination"], data)
        del data["Linear"]
        self.write("destination.json", data)
        with self.assertRaises((KeyError, ValueError)):
            self.check("BlenderCycles")


if __name__ == "__main__":
    unittest.main()
