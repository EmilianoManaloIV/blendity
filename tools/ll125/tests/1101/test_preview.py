# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU reference pixels and graph wiring checks. Unreal replay and captures run separately."""
import math
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
CPP = ROOT / "bridges/unreal/BlendityLiveLink/Source/BlendityLiveLink/Private/LinkMaterials.cpp"
SOURCE = CPP.read_text(encoding="utf-8")
GRAPH = re.sub(r"\s+", "", SOURCE)


class MaterialPreview(unittest.TestCase):
    def test_packed_texture_preserves_channel_order_and_cutoff_equality(self):
        # Source is metallic, opacity, occlusion, roughness. Select in RGBA space.
        source = bytes((231, 255, 11, 99))
        orm = bytes(source[i] for i in (2, 3, 0, 1))
        self.assertEqual(orm, bytes((11, 99, 231, 255)))
        self.assertEqual(0.5 * orm[3] / 255, 0.5)
        self.assertIn('"OcclusionMap","RoughnessMap","MetallicMap","OpacityMap"', GRAPH)
        for index, slot in enumerate(("AmbientOcclusion", "Roughness", "Metallic")):
            self.assertRegex(GRAPH, rf"Out->{slot}\.Expression=[^;]*Channel\(Masks,{index}\)")
        self.assertIn("Channel(Base,3)", GRAPH)
        self.assertIn("Channel(Masks,3)", GRAPH)
        self.assertIn("OpacityMaskClipValue=0", GRAPH)
        self.assertIn('Alpha,Scalar(TEXT("Cutoff"))', GRAPH)
        self.assertIn("Out->Opacity.Expression=Alpha", GRAPH)

    def test_grazing_light_exposes_inverted_green(self):
        # The same tangent direction authored in +Y or -Y must face the same light.
        light = (0, -math.sqrt(0.99), 0.1)
        for green, inverted in ((0.8, False), (0.2, True)):
            normal = (0, (2 * green - 1) * (1 if inverted else -1), 0.8)
            self.assertAlmostEqual(math.dist(normal, (0, 0, 0)), 1)
            self.assertGreater(sum(n * l for n, l in zip(normal, light)), 0.67)
        self.assertIn('S["flip_green"].boolean()?1.f:-1.f', GRAPH)
        self.assertIn('FLinearColor(2,2*Sign,2)', GRAPH)
        self.assertIn('FLinearColor(-1,-Sign,-1)', GRAPH)

    def test_emission_and_repeat_across_vertical_seam(self):
        self.assertEqual(tuple(x * 4 for x in (1, 0.25, 0)), (4, 1, 0))
        self.assertIn('float(Strength.number(1))', GRAPH)
        self.assertIn('Out->EmissiveColor.Expression=', GRAPH)
        scale, offset = 2.5, 0.125
        for v in (0, 0.34999, 0.35, 0.35001, 1):
            top = (1 - v) * scale + (1 - scale - offset)
            self.assertAlmostEqual(top % 1, (1 - (v * scale + offset)) % 1)
        self.assertIn("1-Scale[1].number(1)-Offset[1].number()", GRAPH)
        self.assertIn("Tex->Coordinates.Expression=UV", GRAPH)

    def test_reject_before_replacing_preview_and_keep_local_edits(self):
        write = GRAPH.index("Target.Reset(")
        self.assertLess(write, GRAPH.index("Next.Apply("))
        for guard in ('S["version"].number()!=1', 'Last->Edited(Target.Get())',
                      'Instance->Parent!=Graph.Get()', 'if(!Packed)'):
            self.assertLess(GRAPH.index(guard), write)
        for param in ("Texture", "Scalar", "Vector"):
            self.assertIn(f"Get{param}ParameterValue(", GRAPH)
        self.assertIn('!J.has("surface")&&!J.has("gltf")', GRAPH)


if __name__ == "__main__":
    unittest.main()
