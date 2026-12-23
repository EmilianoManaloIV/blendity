# SPDX-License-Identifier: GPL-2.0-or-later
"""CPU source contract checks. Engine behaviour is covered separately in README.md."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[4]
PRIVATE = ROOT / "bridges/unreal/BlendityLiveLink/Source/BlendityLiveLink/Private"
SOURCE = (PRIVATE / "LinkStaticAssets.cpp").read_text(encoding="utf-8")


class StaticAssets(unittest.TestCase):
    def test_lightmap_uses_channel_one_on_every_lod(self):
        self.assertIn("SetLightMapCoordinateIndex(1)", SOURCE)
        self.assertIn("CommitMeshDescription(I)", SOURCE)
        self.assertIn("GetNumTexCoords() < 2", SOURCE)
        self.assertIn("GetNumLODs() != R.Lods.Num()", SOURCE)
        self.assertIn("bUseFullPrecisionUVs = true", SOURCE)

    def test_invalid_requests_stop_before_package_creation(self):
        save = SOURCE.split("UStaticMesh* Save(", 1)[1]
        self.assertLess(save.index("!Validate("), save.index("CreatePackage("))
        self.assertIn('TEXT("/Game/")', SOURCE)
        self.assertIn("IsValidLongPackageName", SOURCE)
        self.assertIn("R.bGenerateMissing ? 1 : 2", SOURCE)
        self.assertIn("!Material->IsAsset()", SOURCE)

    def test_reject_dirty_material_before_copy(self):
        self.assertIn("Material->GetPackage()->IsDirty()", SOURCE)

    def test_reject_opaque_non_surface_material(self):
        self.assertIn("Material->GetMaterial()->MaterialDomain != MD_Surface", SOURCE)

    def test_nanite_requires_supported_shading_as_well_as_blend(self):
        self.assertIn("!Nanite::IsSupportedShadingModel(Material->GetShadingModels())", SOURCE)
        self.assertIn("!Nanite::IsSupportedBlendMode(*Material)", SOURCE)

    def test_native_unwrap_checks_generated_channel_on_each_lod(self):
        build = SOURCE.split("static void Build(", 1)[1].split("\n}", 1)[0]
        self.assertLess(build.index("FinishCompilation("), build.index("!BuiltCharts(Level)"))
        self.assertIn("Mesh.GetRenderData()->LODResources", build)

    def test_degenerate_built_uv2_rejected_even_with_two_channels(self):
        check = SOURCE.split("static bool BuiltCharts(", 1)[1].split("\n}", 1)[0]
        self.assertIn("Level.IndexBuffer.GetArrayView()", check)
        self.assertIn("Buffer.GetVertexUV(Indices[I + J], 1)", check)
        self.assertIn("B.X * C.Y == B.Y * C.X", check)
        self.assertIn("P.ContainsNaN()", check)

    def test_replay_checks_ownership_before_writing(self):
        save = SOURCE.split("UStaticMesh* Save(", 1)[1]
        before = save.split("CreatePackage(", 1)[0]
        self.assertIn("DoesPackageExist", before)
        self.assertIn("GetMetaData().GetValue", before)
        self.assertIn("IsDirty()", before)
        self.assertIn("return Existing", before)
        self.assertIn("UPackage::SavePackage(", save)

    def test_binding_is_undoable_and_keeps_component_overrides(self):
        bind = SOURCE.split("bool Bind(", 1)[1].split("\n}", 1)[0]
        self.assertLess(bind.index("Target.Modify()"), bind.index("Target.SetStaticMesh("))
        self.assertIn("SetMobility(EComponentMobility::Static)", bind)
        self.assertNotIn("SetMaterial(", bind)
        self.assertNotIn("ClearOverride", bind)
        self.assertIn("R.Collision->AggGeom", SOURCE)


if __name__ == "__main__":
    unittest.main()
