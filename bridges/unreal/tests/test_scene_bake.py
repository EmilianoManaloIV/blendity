# SPDX-License-Identifier: GPL-2.0-or-later
"""1313 CPU source guards. Native save and cold reopen still require the UE room trial."""
from pathlib import Path
import re
import unittest


PRIVATE = Path(__file__).resolve().parents[1] / "BlendityLiveLink/Source/BlendityLiveLink/Private"


def source(path):
    code = (PRIVATE / path).read_text(encoding="utf-8")
    return re.sub(r"\s+", " ", re.sub(r"//[^\n]*|/\*.*?\*/", "", code, flags=re.S))


class SceneBake(unittest.TestCase):
    def setUp(self):
        self.bake = source("LinkSceneBake.cpp")
        self.material = source("LinkMaterials.cpp").split("struct FSceneAssets", 1)[1]

    def ordered(self, code, *steps):
        start = 0
        for step in steps:
            index = code.find(step, start)
            self.assertGreaterEqual(index, 0, f"Missing or out of order: {step}")
            start = index + len(step)

    def test_only_local_click_can_bake_and_level_save_stays_manual(self):
        callers = [p.name for p in PRIVATE.glob("*.cpp")
                   if re.search(r"(?<!::)\bBakeScene\s*\(", source(p))]
        self.assertEqual(callers, ["BlendityLiveLinkModule.cpp"])
        self.ordered(source(callers[0]), '"BakeScene"', ".OnClicked_Lambda", "Client.BakeScene(Error)",
                     "FText::FromString(Error)")
        self.assertIn("P.ObjectFlags = RF_Transient", source("BlendityLinkApplier.cpp"))
        self.assertNotRegex(self.bake, r"Save(Map|Level|Package|DirtyPackages)\s*\(")

    def test_reject_unsettled_unowned_or_conflicting_previews_before_writing(self):
        checks, _ = self.bake.split("BlenditySurface::SaveInstances", 1)
        for guard in ("!IsConnected()", "!Link->CanWrite(Error)", "Link->Objects.IsEmpty()",
                      "Link->DirtyMesh", "Link->Deforming", "IsPartitionedWorld()",
                      "Actor->GetLevel() == Link->Destination.Get()", "Actor->HasAnyFlags(RF_Transient)",
                      '!Actor->ActorHasTag(TEXT("BlendityLocalOverride"))', "!Actor->ActorHasTag(Tag)",
                      "Actor->GetAttachParentActor() != Link->Alive(*Parent)",
                      "Link->AppliedBodies.FindRef(Id).Get() != Mesh", "Applied->FindRef(I).Get() != Mid", "!BlendityUneditedMaterial(Mid)",
                      "OwnerTags.Contains(Tag)"):
            with self.subTest(guard=guard):
                self.assertIn(guard, checks)
        applier = source("BlendityLinkApplier.cpp")
        self.assertIn("AppliedBodies.Add(Id, Mesh)", applier)
        self.assertIn("AppliedBodies.Remove(Id)", applier)
        self.assertIn("FGuid::NewGuid()", checks)
        self.ordered(self.material, "FindPackage(", "DoesPackageExist(", "CreatePackage(",
                     "!IFileManager::Get().FileExists(", "UPackage::SavePackage(")

    def test_pending_or_replaced_material_cannot_bake_previous_mid(self):
        checks = self.bake.split("BlenditySurface::SaveInstances", 1)[0]
        self.ordered(checks, "!Link->Bulk->Jobs.empty()", "Slot = Geometry->slots[I]",
                     "!Link->Bulk->Current(*Link, Id)", "Link->Bulk->Materials.Find(Instance->Keys[Slot])",
                     "Expected->Get() != Mid", "Link->Materials.Find((*Keys)[Slot])",
                     "Expected->Get() != Mid", "Body.Slots.Add(Mid)")

    def test_current_owners_keep_identity_mesh_attributes_and_slot_bindings(self):
        self.assertNotRegex(self.bake, r"SpawnActor|DestroyActor|DetachFromActor|SetActorGuid")
        self.ordered(self.bake, "Pair : Link->Objects", "Pair : Link->Parts",
                     "Request.MaterialSlots.Add(Slot.ImportedMaterialSlotName)",
                     "Request.Materials.Add(Instances.FindRef(Mid))",
                     "Request.Lods.Add(Body.Original->GetMeshDescription(I))",
                     "BlendityStaticAssets::Save(Request, Error)")
        self.assertIn("Mesh.CreateMeshDescription(I, *R.Lods[I])", source("LinkStaticAssets.cpp"))

    def test_texture_pixels_and_material_values_have_saved_sources(self):
        self.ordered(self.material, "PF_B8G8R8A8", "Bulk.GetBulkDataSize()", "Bulk.LockReadOnly()",
                     "Image->Source.Init(Mip.SizeX, Mip.SizeY, 1, 1, TSF_BGRA8, Bytes)", "Bulk.Unlock()",
                     "Image->SRGB = Source->SRGB", "if (!Write(Image)) return nullptr",
                     "if (!Texture) return false", "if (!Write(Saved)) return false",
                     "Instance->SetParentEditorOnly(Saved)", "SetVectorParameterValueEditorOnly",
                     "SetScalarParameterValueEditorOnly", "SetTextureParameterValueEditorOnly",
                     "if (!Write(Instance)) return false")

    def test_native_components_survive_explicit_bake_without_promoting_helpers(self):
        self.ordered(self.bake, "Component->GetOuter() == Actor", "Component->GetOwner() == Actor",
                     "EComponentCreationMethod::Native", "Root->GetAttachParent() != (Parent ? Parent->GetRootComponent()",
                     "Out.Add(Root)", "AActor::StaticClass()",
                     "Root->HasAllFlags(RF_Transient | RF_DefaultSubObject)",
                     "GetStaticMeshComponent() == Root", "GetCameraComponent()", "!Owned(Camera)",
                     "Camera->HasAllFlags(RF_Transient | RF_DefaultSubObject)",
                     "Camera->GetAttachParent() != Root", "Out.Add(Camera)")
        self.assertNotIn("GetComponents(", self.bake)
        self.ordered(self.bake, "SceneComponents(Actor, false, Components)", "SceneComponents(Part, true, Components)",
                     "BlenditySurface::SaveInstances", "BlendityStaticAssets::Save",
                     "SceneComponents(Actor, false, Current)", "SceneComponents(Part, true, Current)",
                     "Current != Components", "Body.Component->OverrideMaterials[I]", "StillOwned(false)", "SetStaticMesh(Body.Saved)", "StillOwned(true)",
                     "Bodies[I].Component->GetStaticMesh() == Bodies[I].Saved", "EmptyOverrideMaterials()",
                     "Entry : Components", "Entry->ClearFlags(RF_Transient)", "Entry->SetFlags(RF_Transactional)",
                     "Actor->GetClass() == AActor::StaticClass()) Actor->AddInstanceComponent(Root)",
                     "MarkPackageDirty()")
        self.assertEqual(self.bake.count("AddInstanceComponent("), 1)

    def test_local_slot_overlays_and_callback_ownership_edits_block_promotion(self):
        self.ordered(self.bake, "GetComponentMaterialSlotsOverlayMaterial()", "if (Overlay) return true",
                     "OriginalTags.Add(Actor, Actor->Tags)", "HasSlotOverlay(Component, 0)",
                     "OriginalTags.Add(Part, Part->Tags)", "Pair.Key->Tags != Pair.Value",
                     "OwnerTags.Contains(Tag)", "!NoConflicts()", "BlenditySurface::SaveInstances",
                     "Current != Components || !NoConflicts()", "HasSlotOverlay(Body.Component, 0)",
                     "StillOwned(false)", "SetStaticMesh(Body.Saved)", "StillOwned(true)", "EmptyOverrideMaterials()")

    def test_save_failures_stop_promotion_and_cleanup_spares_baked_actors(self):
        self.ordered(self.bake, "if (!BlenditySurface::SaveInstances(Folder, Instances, Error)) return false",
                     "if (!Body.Saved) return false", "!Link->CanWrite(Error)",
                     "Body.Component->GetStaticMesh() != Body.Original",
                     "if (!Body.Component->SetStaticMesh(Body.Saved))", "SetStaticMesh(Bodies[I].Original)",
                     "return false", "EmptyOverrideMaterials()", "Actor->ClearFlags(RF_Transient)",
                     "MarkPackageDirty()", "Hold()", "ClearPreviews()", "Applier.Reset()", "return true")
        self.ordered(source("BlendityLinkApplier.cpp"), "::ClearPreviews()", "A->HasAnyFlags(RF_Transient)",
                     "W->DestroyActor(A", "Parts) Discard", "Objects) Discard")


if __name__ == "__main__":
    unittest.main()
