# SPDX-License-Identifier: GPL-2.0-or-later
"""Receiver message fixtures for the collector. These do not run editors."""
import hashlib
from pathlib import Path
import struct
import tempfile
import unittest

import check
import probes


def unreal_log():
    commands = [
        "Bake.Check /Game/BlendityStage/Wrong1131Static",
        "Bake.Check /Game/BlendityStage/Room",
        "Atlas.Inspect Room 11 12 13",
        "Atlas.Inspect Room 11 12 14",
        "Atlas.Inspect Direction 11 12 13",
        "Atlas.Inspect Mask 11 12 13",
    ]
    replies = [
        "Warning: Specify the current staged map outside Play with no build running",
        "Display: Eligible for CPU Lightmass preview. Verify UV padding and Swarm availability.",
        "Display: Tone-mapped page (indirect only), no GI applied. Open D:/stage/Room-123.bmp",
        "Warning: Stale revisions",
        "Warning: Only RGB pages supported. Export without direction or masks",
        "Warning: Only RGB pages supported. Export without direction or masks",
    ]
    return "".join(f"[0]Cmd: Blendity.{cmd}\r\n[1]LogBlendityBake: {reply}\r\n"
                   for cmd, reply in zip(commands, replies)).encode()


UNITY = (b"BAKE1131|Unity/URP|eligible|excluded|legacy-import|not-tested|"
         b"Directional lighting is unverified.|Shadow mask channel assignments are unverified.\n")
GODOT = (b"BAKE1131|Godot/Mobile|eligible|Preserve native data. Stage a fresh copy.|preview|"
         b"Invalid or stale binding. Refresh this owner's lighting."
         + b"|Request color only. Direction and shadow masks are unsupported." * 2 + b"\n")
BLENDER = (b"BAKE1131|Blender/Cycles|cycles-stage|Missing lightmap UV layer Missing1131|"
           b"preview|Missing or stale atlas binding"
           + b"|Only color pages supported. Rebuild without direction or shadow mask" * 2 + b"\n")
LOGS = {"Unity/URP": UNITY, "Godot/Mobile": GODOT, "Blender/Cycles": BLENDER,
        "Unreal/Static lighting": unreal_log()}


class ProbeTests(unittest.TestCase):
    def test_records(self):
        for profile, raw in LOGS.items():
            with self.subTest(profile=profile):
                data = b"\xef\xbb\xbfstartup\r\n" + raw
                result = probes.collect(profile, data)
                self.assertEqual(result["profile"], profile)
                self.assertEqual(result["log_sha256"], hashlib.sha256(data).hexdigest())
                self.assertEqual(set(result["observations"]),
                                 {"native", "negative", "color", "stale", "direction", "mask"})
                for invalid in (b"", data + data):
                    with self.assertRaises(ValueError):
                        probes.collect(profile, invalid)

    def test_unsupported_pipeline(self):
        hdrp = UNITY.replace(b"URP", b"HDRP")
        with self.assertRaises(ValueError):
            probes.collect("Unity/HDRP", hdrp)
        reason = b"Color page decoding is unsupported in HDRenderPipelineAsset."
        result = probes.collect("Unity/HDRP", hdrp.replace(b"legacy-import", reason))
        self.assertEqual(result["observations"]["color"], reason.decode())

    def test_unreal_profile(self):
        lumen = unreal_log().replace(b"Wrong1131Static", b"Wrong1131Lumen").replace(
            b"Eligible for CPU Lightmass preview. Verify UV padding and Swarm availability.",
            b"Lumen GI or unknown GI settings. Keep dynamic lighting or inspect the atlas")
        self.assertTrue(probes.collect("Unreal/Lumen", lumen)["observations"]["native"].startswith("Lumen GI"))
        with self.assertRaises(ValueError):
            probes.collect("Unreal/Static lighting", lumen.replace(b"Wrong1131Lumen", b"Wrong1131Static"))
        with self.assertRaises(ValueError):
            probes.collect("Unreal/Path tracing", unreal_log())

    def test_contradictions(self):
        for profile, raw in (
            ("Unity/Built-in", UNITY),
            ("Unity/URP", UNITY.replace(b"excluded", b"eligible")),
            ("Godot/Mobile", GODOT.replace(b"Preserve native data.", b"Overwrite")),
            ("Godot/Mobile", GODOT.replace(b"Request color only.", b"accepted", 1)),
            ("Blender/Cycles", BLENDER.replace(b"Missing or stale atlas binding", b"decoded")),
            ("Unreal/Lumen", unreal_log()),
            ("Unreal/Static lighting", unreal_log().replace(b"11 12 14", b"11 12 13")),
            ("Unreal/Static lighting", unreal_log().replace(b"Stale revisions", b"Wrong page")),
        ):
            with self.subTest(profile=profile), self.assertRaises(ValueError):
                probes.collect(profile, raw)

    def test_artifacts(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            for profile, raw in LOGS.items():
                folder = root / profile
                folder.parent.mkdir()
                if profile.startswith("Unity"):
                    folder.mkdir()
                else:
                    probes.write_pairs(folder)
                    self.assertEqual((folder / "Room.bab").read_bytes()[4:12],
                                     struct.pack("<Q", 0x0f75d26558ca5ea1))
                (folder / "probe.log").write_bytes(raw)
            path = root / "Unreal/Static lighting/preview.bmp"
            bmp = struct.pack("<2sI4xIIIIHH24x", b"BM", 62, 54, 40, 1, 2, 1, 32)
            path.write_bytes(bmp + bytes([0, 0, 213, 255, 0, 188, 0, 255]))
            self.assertEqual(set(check.preflight(root, LOGS)), set(LOGS))
            for asset in (path, root / "Godot/Mobile/Room.bab", root / "Blender/Cycles/Mask.bap"):
                original = asset.read_bytes()
                asset.write_bytes(original[:-1] + bytes([original[-1] ^ 1]))
                with self.subTest(asset=asset), self.assertRaises(ValueError):
                    check.preflight(root, LOGS)
                asset.write_bytes(original)

    def test_mesh_preflight_scope(self):
        report = probes.collect("Godot/Mobile", GODOT.replace(
            b"eligible", b"Use an editor with a supported rendering device and lightmapper."))
        row = dict(probe_sha256=report["log_sha256"], status="native")
        for route in ("volume", "recapture"):
            check.check_probe(dict(row, route=route), report)
        for route, status in (("native", "native"), ("partial", "native"), ("partial", "imported"),
                              ("direction", "preview"), ("color", "imported")):
            with self.subTest(route=route, status=status), self.assertRaises(ValueError):
                check.check_probe(dict(row, route=route, status=status), report)
        check.check_probe(dict(row, route="color", status="preview"), report)
        with self.assertRaisesRegex(ValueError, "wrong probe"):
            check.check_probe(dict(row, route="volume", probe_sha256="bad"), report)
