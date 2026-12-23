# SPDX-License-Identifier: GPL-2.0-or-later
"""Cross-check capture automation against j1130's event records without launching editors."""
from pathlib import Path
import math
import struct
import zlib
import sys
import tempfile
import unittest
from unittest.mock import patch

import capture
import collect
import test_visual

sys.path.insert(0, str(collect.TOOLS / "ll125/live"))
import test_live


class Joined(unittest.TestCase):
    def test_zip_half_reference(self):
        def attr(key, tag, payload):
            return key + b"\0" + tag + b"\0" + struct.pack("<I", len(payload)) + payload

        channels = b"".join(bytes([c, 0]) + struct.pack("<4I", 1, 0, 1, 1) for c in b"BGR")
        head = (struct.pack("<II", 20000630, 2) + attr(b"channels", b"chlist", channels + b"\0")
                + attr(b"compression", b"compression", b"\3")
                + attr(b"dataWindow", b"box2i", struct.pack("<4i", 0, 0, 1919, 1079)) + b"\0")
        row = b"".join(struct.pack("<e", n)*1920 for n in (-.5, 1, 2))

        def encode(count):
            data = row*count
            order = data[::2] + data[1::2]
            return zlib.compress(order[:1] + bytes((b-a+128) % 256 for a, b in zip(order, order[1:])))

        chunks = {n: encode(n) for n in (8, 16)}
        offsets, blocks = bytearray(), bytearray()
        for y in range(0, 1080, 16):
            offsets.extend(struct.pack("<Q", len(head)+68*8+len(blocks)))
            chunk = chunks[min(16, 1080-y)]
            blocks.extend(struct.pack("<II", y, len(chunk))+chunk)
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "reference.exr"
            path.write_bytes(head + offsets + blocks)
            pixels = collect.exr(path)
            self.assertEqual(len(pixels), 1920*1080*12)
            self.assertEqual(struct.unpack("<3f", pixels[-12:]), (2, 1, -.5))
            path.write_bytes(head + offsets + blocks[:-1])
            with self.assertRaises(ValueError):
                collect.exr(path)

    def test_png_to_diagnostic(self):
        fixture = test_visual.VisualAcceptance()
        self.addCleanup(fixture.doCleanups)
        fixture.setUp()
        folder, sheet = fixture.folder, fixture.pair
        shot = {"tick": 105}
        inputs = {"scene": "b"*64, "json": "c"*64}
        sheet.update(joined=test_live.REV, scene="mansion", profile="UnityUrp", eye="Mono",
                     shot=shot, stage="initial", inputs=inputs, native_scene="Assets/Test.unity")
        pixels = bytearray([128]) * (1920*1080*3)
        for name, side in (("reference.png", "reference"), ("image.png", "destination")):
            del sheet[side]["Linear"]
            if side == "destination":
                pixels[12] = 255
            collect.image_compare.write_png(str(folder / name), 1920, 1080, pixels)
        info = dict(sheet["destination"]["Display"], scene=sheet["native_scene"], image="image.png",
                    output="Display PNG", near=.1, far=1000, orthographic=False, aspect=16/9,
                    verticalFov=math.degrees(2*math.atan(.2025)))
        test_live.write(folder / "image.png.json", info)
        test_live.write(folder / "reference.json", dict(sheet, filename="room.scene"))
        log = folder / "reference.log"
        for text in ("Active Camera: door", "Opened room.scene (3 objects)\nActive Camera: other"):
            log.write_text(text, encoding="utf8")
            with self.assertRaises(ValueError):
                capture.seal(folder, sheet)
        log.write_text("Opened room.scene (3 objects)\nActive Camera: door", encoding="utf8")
        capture.seal(folder, sheet)

        def compare():
            return collect.collect(folder, fixture.root / "normalized", fixture.root, "mansion",
                                   "UnityUrp", test_live.REV, inputs, shot, "Mono", None)

        result = compare()
        self.assertEqual(result["failures"], ["color"])
        self.assertIn("missing scene-linear", result["reason"])
        (folder / "image.png").write_bytes(b"stale")
        with self.assertRaisesRegex(ValueError, "digest"):
            compare()

    def test_live_binding(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            test_live.fixture(root, "mansion")
            file = root / "mansion/unity.json"
            data = collect.verify.read(file)
            data["profile"] = "UnityUrp"
            test_live.write(file, data)
            link = dict(sender="one", binding="b-mansion", peer="unity", stage="rejoined",
                        seq=1, session="unity1")

            def check():
                collect.bind_live(root, root, "mansion", "UnityUrp", test_live.REV, link)

            check()
            for field, stale in dict(sender="other", binding="old", session="unity0",
                                     seq=2, stage="initial", peer="unreal").items():
                with patch.dict(link, {field: stale}), self.assertRaises(ValueError):
                    check()
            file.with_suffix(".log").write_bytes(b"stale")
            with self.assertRaises(ValueError):
                check()

    @patch("capture.launch")
    def test_commands(self, launch):
        folder = Path("shot")
        capture.reference("editor", Path("copy/room.scene"), folder, True)
        args = launch.call_args.args[0]
        commands = args[args.index("--cmd")+1::2]
        self.assertEqual(commands[:3], ["open " + str(Path("copy/room.scene")),
                                       "blockout wait", "activecamera"])
        self.assertIn("render wait", args)
        self.assertIn("saverender " + str(folder / "reference.exr"), args)
        for profile, flag in (("UnityUrp", "-executeMethod"), ("GodotMobile", "--script"),
                              ("BlenderCycles", "--disable-autoexec")):
            capture.receive("engine", Path("copy"), folder,
                            dict(profile=profile, eye="Mono", destination={"Display": {}}))
            self.assertIn(flag, launch.call_args.args[0])
        self.assertEqual(capture.unreal("UnrealLumen", dict(lens=50, sensor_mm=36, exposure_ev=0),
                                        dict(fog=1, bloom=.2, vignette=.4)),
                         "Blendity.Capture UnrealLumen 1920 1080 0 0 1920 1080 50 36 0 1 0.2 0.4")


if __name__ == "__main__":
    unittest.main()
