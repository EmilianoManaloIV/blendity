# SPDX-License-Identifier: GPL-2.0-or-later
"""Independent CPU fixtures and optional UE capture acceptance checks."""
import hashlib
import math
import re
from pathlib import Path
import struct
import sys
import unittest

ROOT = Path(__file__).resolve().parents[4]
SOURCE = ROOT / "bridges/unreal/BlendityLiveLink/Source/BlendityLiveLink/Private/LinkRender.cpp"
CASES = [
    ("UnrealLumen", 1080, 1920, 0, 0, 1080, 1920, 50, 36),
    ("UnrealStatic", 1920, 1080, 0, 0, 1920, 1080, 50, 36),
    ("UnrealPath", 1920, 1080, 24, 120, 1840, 840, 50, 36),
    ("UnrealStatic", 1920, 1080, 24, 120, 1840, 840, 7.2, 0),
]


def landmark(case, depth):
    """Camera-space metres, origin at top left edge, continuous pixel coordinates."""
    _, width, height, x, y, _, _, lens, sensor = case
    span = sensor * depth / lens if sensor else lens
    return width / 2 + 1.8 * width / span - x, height / 2 - .9 * width / span - y


def request(case):
    return " ".join(map(str, case)) + " 0 1 0.2 0.4"


def verify_pair(png, case):
    """Verify output structure and sidecar. Landmarks still need image inspection."""
    with png.open("rb") as stream:
        header = stream.read(24)
        signature, tag, width, height = struct.unpack(">8s4x4sII", header)
        digest = hashlib.sha1(header, usedforsecurity=False)
        for chunk in iter(lambda: stream.read(65536), b""):
            digest.update(chunk)
    if signature != b"\x89PNG\r\n\x1a\n" or tag != b"IHDR" or (width, height) != case[5:7]:
        raise ValueError("invalid PNG header or dimensions")
    report = png.with_suffix(".txt").read_text(encoding="utf-8-sig")
    if "request=" + request(case) not in report.splitlines():
        raise ValueError("request mismatch")
    if re.findall(r"^png_sha1=(.*)$", report.lower(), re.M) != [digest.hexdigest()]:
        raise ValueError("PNG digest mismatch")
    if not re.search(r"^engine=\S.*? gpu=\S.*? frame=\d+ fog_flag=1 motion_blur=off aa=off$", report, re.M):
        raise ValueError("missing engine or GPU evidence")
    path = case[0] == "UnrealPath"
    if ("Skipped bloom and vignette translation." in report) != path:
        raise ValueError("unexpected post translation status")
    if path:
        for name in ("bloom", "vignette"):
            values = re.findall(r"\b" + name + r"=(\S+)", report)
            if len(values) != 1 or not math.isfinite(float(values[0])):
                raise ValueError("invalid native post " + name)
    elif not {"bloom=0.2", "vignette=0.4"}.issubset(report.split()):
        raise ValueError("incorrect raster post")
    for field in ("camera=", "pose=", "near_cm=", "manual=1", "bias_ev=0", "No parity claim"):
        if field.endswith("="):
            present = any(line.startswith(field) and line[len(field):].strip() for line in report.splitlines())
        elif "=" in field:
            present = field in report.split()
        else:
            present = field in report
        if not present:
            raise ValueError("missing report field " + field)


class Fixtures(unittest.TestCase):
    def test_portrait_landscape_cinema_and_ortho(self):
        for case, expected in zip(CASES, [(810, 825), (1440, 300), (1416, 180), (1416, 180)]):
            self.assertLess(math.dist(landmark(case, 10), expected), 1e-8)
        self.assertEqual(landmark(CASES[-1], 10), landmark(CASES[-1], 20))
        self.assertNotEqual(landmark(CASES[0], 10), landmark(CASES[0], 20))

    def test_header_and_report_rejection_then_recovery(self):
        from unittest.mock import mock_open, patch
        png = Path("fixture.png")
        header = struct.pack(">8s4x4sII", b"\x89PNG\r\n\x1a\n", b"IHDR", 1840, 840)
        header += b"synthetic payload"
        digest = hashlib.sha1(header, usedforsecurity=False).hexdigest().upper()
        report = ("request=" + request(CASES[2]) + "\ncamera=Room\npose=origin\nnear_cm=10\n"
                  "manual=1 bias_ev=0 bloom=1 vignette=0\nNo parity claim.\n"
                  "engine=5.8 gpu=Mock GPU frame=3 fog_flag=1 motion_blur=off aa=off\n"
                  "Skipped bloom and vignette translation.\npng_sha1=" + digest)
        with patch.object(Path, "open", mock_open(read_data=header)), patch.object(Path, "read_text") as read:
            read.return_value = report
            with self.assertRaisesRegex(ValueError, "dimensions"):
                verify_pair(png, CASES[0])
            with self.assertRaisesRegex(ValueError, "request"):
                verify_pair(png, CASES[3])
            read.return_value = report.replace("manual=1", "manual=0")
            with self.assertRaisesRegex(ValueError, "manual"):
                verify_pair(png, CASES[2])
            for token, reason in ((digest, "digest"), ("Mock GPU", "GPU"), ("5.8", "engine"),
                                  ("Skipped", "translation"), ("bloom=1", "native post")):
                read.return_value = report.replace(token, "0" * 40 if token == digest else "")
                with self.assertRaisesRegex(ValueError, reason):
                    verify_pair(png, CASES[2])
            read.return_value = report
            verify_pair(png, CASES[2])
            raster = report.replace(request(CASES[2]), request(CASES[3])).replace(
                "Skipped bloom and vignette translation.", "")
            read.return_value = raster
            with self.assertRaisesRegex(ValueError, "raster"):
                verify_pair(png, CASES[3])
            read.return_value = raster.replace("bloom=1 vignette=0", "bloom=0.2 vignette=0.4")
            verify_pair(png, CASES[3])

    def test_capability_guards(self):
        code = SOURCE.read_text(encoding="utf-8")
        checks = code[code.index("static FString CheckProfile"):code.index("static void Configure")]
        for guard in ("GUsingNullRHI", "ShouldCompileRayTracingShadersForProject", "GetSupportsPathTracing",
                      "GRHISupportsRayTracingShaders", "r.PathTracing", "GRHISupportsInlineRayTracing",
                      "GRHISupportsRayTracingDispatchIndirect", "DoesProjectSupportDistanceFields",
                      "TypedUAVLoad", "r.Lumen.DiffuseIndirect.Allow", "r.Lumen.Reflections.Allow",
                      "bForceNoPrecomputedLighting"):
            self.assertIn(guard, checks)
        for guard in ("bOverride_BloomIntensity = Raster", "bOverride_VignetteIntensity = Raster",
                      'Raster = Shot.Profile != TEXT("UnrealPath")', "HasDigit", "GPU readback timed out"):
            self.assertIn(guard, code)

    def test_source_contract(self):
        # Structural guards only. UE behavior needs the editor matrix.
        code = SOURCE.read_text(encoding="utf-8")
        for guard in ("X + W <= Width", "Y + H <= Height", "W > 0", "H > 0",
                      "FMath::IsFinite", "IsRayTracingEnabled", "DoesPlatformSupportLumenGI",
                      "IsStaticLightingAllowed", "AEM_Manual", "FGuid::NewGuid", "Saved && !Cancelled"):
            self.assertIn(guard, code)
        for guard in ("Shot.Parse(Args)", "CheckProfile(Shot,"):
            self.assertLess(code.index(guard), code.index("Active->Submit"))
        for mutation in ("Camera.Set", "SetViewTarget(", "SetCVar(", "SaveConfig("):
            self.assertNotIn(mutation, code)


if __name__ == "__main__":
    if sys.argv[1:2] == ["commands"]:
        for i, case in enumerate(CASES):
            print(i, "Blendity.Capture", request(case), "expected landmark", landmark(case, 10))
    elif sys.argv[1:2] == ["verify"]:
        verify_pair(Path(sys.argv[3]), CASES[int(sys.argv[2])])
        print("PNG header and report passed. Inspect the rendered landmark separately.")
    else:
        unittest.main()
