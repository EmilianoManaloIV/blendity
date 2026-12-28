# SPDX-License-Identifier: GPL-2.0-or-later
"""End-to-end synthetic observations, never engine or qualification evidence."""
from copy import deepcopy
import json
from pathlib import Path
import struct
import tempfile
import unittest

import capture
import collect
import gallery_camera


def write_half(path):
    def attr(name, kind, data):
        return name + b"\0" + kind + b"\0" + struct.pack("<I", len(data)) + data

    channels = b"".join(bytes([c, 0]) + struct.pack("<4I", 1, 0, 1, 1) for c in b"BGR")
    window = struct.pack("<4i", 0, 0, 1919, 1079)
    header = (struct.pack("<II", 20000630, 2) + attr(b"channels", b"chlist", channels + b"\0")
              + attr(b"compression", b"compression", b"\0") + attr(b"dataWindow", b"box2i", window)
              + attr(b"displayWindow", b"box2i", window) + attr(b"lineOrder", b"lineOrder", b"\0")
              + attr(b"pixelAspectRatio", b"float", struct.pack("<f", 1))
              + attr(b"screenWindowCenter", b"v2f", bytes(8))
              + attr(b"screenWindowWidth", b"float", struct.pack("<f", 1)) + b"\0")
    first = len(header) + 8*1080
    with path.open("wb") as stream:
        stream.write(header)
        stream.write(struct.pack("<1080Q", *(first+y*(8+1920*6) for y in range(1080))))
        for y in range(1080):
            stream.write(struct.pack("<II", y, 1920*6))
            for v in (-.5, .25, 2 if y == 0 else 4):
                stream.write(struct.pack("<e", v)*1920)


def matrix(*values):
    return {f"e{i//4}{i%4}": value for i, value in enumerate(values)}


class UrpEvidence(unittest.TestCase):
    def write(self, name, data):
        (self.root / name).write_text(json.dumps(data), encoding="utf8")

    def digest(self, name):
        return collect.verify.digest(self.root / name)

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.out = self.root / "normalized"
        defaults = dict(resolution=[1920, 1080], verticalFov=90, exposureEV=0)
        shot = dict(tick=60, xyz=[1, 2, 3], target=[1, 2, 4])
        (self.root / "mansion.scene").write_bytes(b"synthetic")
        self.write("mansion.json", dict(id="mansion", version=1, hz=60, camera=defaults,
                                        captures=[shot], sha256=self.digest("mansion.scene")))
        inputs, _ = collect.schedule(self.root, "mansion")
        pair = capture.template("mansion", "UnityUrp", "Mono", "a"*40, inputs, shot)
        cam = gallery_camera.camera(shot, defaults)
        pair.update(stage="initial", route="native", requested_camera=cam,
                    native_camera="door", native_scene="room", reference_camera="Gallery_mansion_60_Mono")
        ids = dict(camera="door", hardware="gpu", build="6000.0.1f1", quality="high")
        pair["destination"]["Display"].update(**ids, near_m=.1, far_m=1000, lens=cam["lens"],
                                              sensor_mm=36, projection="Perspective")
        self.pair = pair
        for name in ("reference.png", "image.png"):
            collect.image_compare.write_png(str(self.root / name), 1920, 1080, bytes([128])*1920*1080*3)
        write_half(self.root / "reference.exr")
        self.raw = self.root / "image.linear.rgb"
        self.raw.write_bytes(struct.pack("<3f", 8, .125, -.25) + bytes(12*(1920*1080-1)))
        self.write("reference.json", dict(pair, filename="room.scene", run="1"*32,
                                          staged="2"*64, binary="3"*64))
        # Looking along +Z. Unity flips camera-space Z and uses a different depth range.
        projection = matrix(.5625, 0, 0, 0, 0, 1, 0, 0, 0, 0, -10001/9999, -2000/9999, 0, 0, -1, 0)
        self.info = dict(**ids, profile="UnityUrp", scene="room", image="image.png", output="Display PNG",
                         colorSpace="Linear", width=1920, height=1080, near=.1, far=1000, orthographic=False,
                         physical=False, orthoSize=5, pending="Verify controls",
                         aspect=16/9, verticalFov=90, shift=dict(x=0, y=0),
                         sensor=dict(x=36, y=24), focalLength=50, projection=projection,
                         worldToCamera=matrix(1, 0, 0, -1, 0, 1, 0, -2, 0, 0, -1, 3, 0, 0, 0, 1))
        self.write("image.png.json", self.info)
        obs = dict(frame=21, renderedFrame=20, timeSeconds=2.75, hdr=True, msaa=1, renderScale=1,
                   postProcessing=False, antialiasing="None", nonJitteredProjection=projection,
                   volumeStack="None", volumePostExposure=1.5)
        self.unity = dict(schema=1, image=self.raw.name, sha256=self.digest(self.raw.name),
                          displaySha256=self.digest("image.png"), displayMetadataSha256=self.digest("image.png.json"),
                          stage="URP post disabled", encoding="RGB32F_LE", origin="top-left",
                          colorSpace="Linear Rec709", targetFormat="R32G32B32A32_SFloat", locked=False,
                          display=dict(obs, passFormat="R8G8B8A8_SRGB", camera=self.info),
                          linear=dict(obs, passFormat="R32G32B32A32_SFloat",
                                      camera=dict(self.info, output="Scene Linear", image=self.raw.name)))
        self.write("image.linear.json", self.unity)
        self.source = dict(version=1, run="1"*32, job=1, profile="Blendity", width=1920, height=1080,
                           eye="Mono", origin="top-left", transparent=False, playing=False, play_time_s=0,
                           animation_frame=0, exposure_ev=0, view="Standard", filtered=False, filters=[],
                           camera=dict(id="1", projection="Perspective", near_m=.1, far_m=1000, physical=False,
                                       vertical_fov_deg=90, lens_mm=None, sensor_width_mm=None,
                                       sensor_height_mm=None, sensor_fit=None, shift_x=0, shift_y=0,
                                       view_matrix=[1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -1, -2, -3, 1],
                                       projection_matrix=[.5625, 0, 0, 0, 0, 1, 0, 0, 0, 0, 10000/9999, 1,
                                                          0, 0, -1000/9999, 0]),
                           sampling=dict(engine="Path", device="CPU", backend="Embree", width=1920,
                                         height=1080, samples=2, target=2, max_bounces=4, clamp_indirect=10,
                                         guiding_updates=0, aperture_radius_m=0, focus_distance_m=10,
                                         denoise="off", seed=None, jitter="pcg-xy",
                                         seed_rule="pcg_hash(pixel*9781+sample*6271+1)"))
        self.log(self.source)
        capture.seal(self.root, self.pair)

    def log(self, source, **linear):
        lines = ["Opened room.scene (3 objects)", "Active Camera: Gallery_mansion_60_Mono"]
        for output, fmt, name in (("Display", "PNG8", "reference.png"), ("Linear", "EXR-half", "reference.exr")):
            data = dict(source, output=output, format=fmt, sha256=self.digest(name))
            if output == "Linear":
                data.update(linear)
            lines.append("BLENDITY_REFERENCE_V1 " + json.dumps(data))
        (self.root / "reference.log").write_text("\n".join(lines), encoding="utf8")

    def ingest(self):
        return collect.collect(self.root, self.out, self.root, "mansion", "UnityUrp", "a"*40,
                               self.pair["inputs"], self.pair["shot"], "Mono", None)

    def reseal(self):
        # Independently seal each synthetic case so a stale outer hash cannot mask a bad observation.
        self.write("observations.json", dict(self.pair, files=collect.receipts(self.root, "UnityUrp")))

    def reject(self):
        self.reseal()
        with self.assertRaises((KeyError, ValueError)):
            self.ingest()
        self.assertFalse(self.out.exists())

    def test_seal_tamper_and_recovery_without_qualification(self):
        with self.assertRaises(FileExistsError):
            capture.seal(self.root, self.pair)
        raw = self.raw.read_bytes()
        self.raw.write_bytes(raw[:-1])
        with self.assertRaisesRegex(ValueError, "digest"):
            self.ingest()
        self.raw.write_bytes(raw)
        result = self.ingest()
        self.assertEqual(result["status"], "blocked")
        self.assertIn("clock", result["reason"])
        self.assertEqual(result["unity"], self.unity)
        self.assertEqual(result["reference"], self.source)
        self.assertFalse((self.out / "pair.json").exists())
        self.assertEqual(collect.verify.read(self.out / "diagnostic.json"), result)
        self.assertEqual((self.out / "destination.Linear.rgb").read_bytes(), raw)
        ref = (self.out / "reference.Linear.rgb").read_bytes()
        self.assertEqual(struct.unpack("<3f", ref[:12]), (2, .25, -.5))
        self.assertEqual(struct.unpack("<3f", ref[-12:]), (4, .25, -.5))
        for name, digest in result["decoded"].items():
            self.assertEqual(self.digest(self.out / name), digest)
        self.assertEqual(collect.receipts(self.root, "UnityUrp"), self.pair["files"])

    def test_bgra_srgb_display_with_float32_linear_stays_diagnostic(self):
        self.unity["display"]["passFormat"] = "B8G8R8A8_SRGB"
        self.write("image.linear.json", self.unity)
        self.reseal()
        result = self.ingest()
        self.assertEqual(result["status"], "blocked")
        self.assertEqual(result["unity"], self.unity)
        self.assertFalse((self.out / "pair.json").exists())
        self.assertEqual(collect.verify.read(self.out / "diagnostic.json"), result)

    def test_resealed_incompatible_display_and_linear_formats_produce_no_output(self):
        srgb = "R8G8B8A8_SRGB"
        half = "R16G16B16A16_SFloat"
        full = "R32G32B32A32_SFloat"
        packed = "B10G11R11_UFloatPack32"
        for display, linear, target in (
                (full, srgb, full), (full, full, full), (half, half, full),
                (half, full, full), (packed, full, full),
                ("R8G8B8A8_UNorm", full, full), ("B8G8R8A8_UNorm", full, full),
                ("RGBA8", full, full), (srgb, srgb, full),
                (srgb, half, full), (srgb, packed, full),
                (srgb, full, half), (srgb, half, half)):
            with self.subTest(display=display, linear=linear, target=target):
                data = deepcopy(self.unity)
                data["display"]["passFormat"] = display
                data["linear"]["passFormat"] = linear
                data["targetFormat"] = target
                self.write("image.linear.json", data)
                self.reject()

    def test_unity_mismatches(self):
        for key, value in (("stage", "Display"), ("origin", "bottom-left"), ("encoding", "RGB8"),
                           ("colorSpace", "sRGB"), ("targetFormat", "RGBA8"), ("locked", True),
                           ("sha256", "0"*64), ("displaySha256", "0"*64), ("displayMetadataSha256", "0"*64)):
            with self.subTest(key=key):
                self.write("image.linear.json", dict(self.unity, **{key: value}))
                self.reject()
        for key, value in (("timeSeconds", 1), ("frame", 22), ("renderedFrame", 21), ("hdr", False),
                           ("locked", True), ("msaa", True), ("postProcessing", True), ("antialiasing", "FXAA"),
                           ("renderScale", .5), ("volumePostExposure", 0), ("volumeStack", None),
                           ("nonJitteredProjection", {}), ("passFormat", "RGBA8")):
            with self.subTest(key=key):
                linear = dict(self.unity["linear"], **{key: value})
                self.write("image.linear.json", dict(self.unity, linear=linear))
                self.reject()
        for key, value in (("worldToCamera", dict(self.info["worldToCamera"], e23=-3)),
                           ("physical", True), ("colorSpace", "Gamma"), ("profile", "UnityHdrp")):
            with self.subTest(key=key):
                info = dict(self.info, **{key: value})
                self.write("image.png.json", info)
                data = deepcopy(self.unity)
                data["displayMetadataSha256"] = self.digest("image.png.json")
                for output in ("display", "linear"):
                    data[output]["camera"][key] = value
                self.write("image.linear.json", data)
                self.reject()

    def test_reference_mismatches(self):
        self.log(self.source, job=2)
        self.reject()
        self.log(self.source, sha256="0"*64)
        self.reject()
        for key, value in (("profile", "UnityUrp"), ("run", "0"*32), ("origin", "bottom-left"),
                           ("locked", True), ("play_time_s", -1), ("animation_frame", None), ("exposure_ev", 1),
                           ("filters", ["bloom"]), ("camera", dict(self.source["camera"], shift_x=.5)),
                           ("sampling", dict(self.source["sampling"], samples=1))):
            with self.subTest(key=key):
                self.log(dict(self.source, **{key: value}))
                self.reject()

    def test_signature_alone_is_a_recoverable_png_error(self):
        path = self.root / "reference.png"
        path.write_bytes(path.read_bytes()[:8])
        self.log(self.source)
        self.reject()

    def test_rehashed_bad_pixels(self):
        raw = self.raw.read_bytes()
        for pixels in (raw[:-1], raw[:-4] + struct.pack("<f", float("nan"))):
            self.raw.write_bytes(pixels)
            self.write("image.linear.json", dict(self.unity, sha256=self.digest(self.raw.name)))
            self.reject()


if __name__ == "__main__":
    unittest.main()
