// SPDX-License-Identifier: GPL-2.0-or-later
#include "BlenditySceneFixture.h"
#include "BlendityLinkApplier.h"
#include "Algo/IndexOf.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshResources.h"
#include "StaticMeshAttributes.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlenditySceneBridgeTest, "Blendity.LiveLink.SceneBridge",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace
{
template<typename FPosition, typename FUV>
void CheckStairTriangle(FAutomationTestBase& Test, const TCHAR* Kind, int32 Section, float Width,
	int32 Authored, int32 Stored, FPosition Position, FUV UV)
{
	const float Z = 100.f * Section;
	const FVector3f Positions[] = {{0.f, 0.f, Z}, {0.f, -100.f * Width, Z}, {100.f, 0.f, Z}};
	const FVector2f UV0[] = {{0.f, 0.f}, {1.f, 0.f}, {0.f, 1.f}};
	const float U = Section ? .625f : .125f;
	const FVector2f UV1[] = {{U, .25f}, {U + .25f, .25f}, {U, .5f}};
	uint8 Seen = 0;
	for (int32 Corner = 0; Corner < 3; ++Corner)
	{
		const FString Label = FString::Printf(TEXT("%s section %d corner %d"), Kind, Section, Corner);
		const int32 Match = Algo::IndexOfByPredicate(Positions,
			[&](const FVector3f& Expected) { return Expected.Equals(Position(Corner)); });
		if (!Test.TestTrue(*(Label + TEXT(" position matches a unique transmitted corner")),
			Match != INDEX_NONE && !(Seen & (1u << Match)))) continue;
		Seen |= uint8(1u << Match);
		Test.TestTrue(*(Label + TEXT(" UV0")), UV(Corner, 0).Equals(UV0[Match]));
		if (Authored == 2)
			Test.TestTrue(*(Label + TEXT(" UV1")), UV(Corner, 1).Equals(UV1[Match]));
		for (int32 Channel = Authored; Channel < Stored; ++Channel)
			Test.TestTrue(*FString::Printf(TEXT("%s padding UV%d is zero"), *Label, Channel),
				UV(Corner, Channel).Equals(FVector2f::ZeroVector));
	}
	Test.TestEqual(*FString::Printf(TEXT("%s section %d contains all transmitted corners"), Kind, Section),
		int32(Seen), 7);
}

void CheckStairUVs(FAutomationTestBase& Test, UStaticMesh& Mesh, int32 Sections, float Width, int32 Authored)
{
	const FMeshDescription* Source = Mesh.GetMeshDescription(0);
	if (Test.TestNotNull(TEXT("preview retains the authored mesh description"), Source))
	{
		const FStaticMeshConstAttributes Attributes(*Source);
		const auto UV = Attributes.GetVertexInstanceUVs();
		Test.TestEqual(TEXT("authored UV element channel count"), Source->GetNumUVElementChannels(), Authored);
		if (Test.TestEqual(TEXT("authored vertex instance UV channel count"), UV.GetNumChannels(), Authored) &&
			Test.TestEqual(TEXT("authored section count"), Source->PolygonGroups().Num(), Sections))
		{
			int32 Section = 0;
			for (const FPolygonGroupID Group : Source->PolygonGroups().GetElementIDs())
			{
				const auto Triangle = Source->GetPolygonGroupTriangles(Group);
				if (Test.TestEqual(TEXT("authored triangles per section"), Triangle.Num(), 1))
				{
					const auto Corners = Source->GetTriangleVertexInstances(Triangle[0]);
					CheckStairTriangle(Test, TEXT("authored"), Section, Width, Authored, Authored,
						[&](int32 Corner) { return Attributes.GetVertexPositions()[Source->GetVertexInstanceVertex(Corners[Corner])]; },
						[&](int32 Corner, int32 Channel) { return UV.Get(Corners[Corner], Channel); });
				}
				++Section;
			}
		}
	}

	const auto& Render = Mesh.GetRenderData()->LODResources[0];
	const auto& UV = Render.VertexBuffers.StaticMeshVertexBuffer;
	const int32 Stored = int32(UV.GetNumTexCoords());
	if (!Test.TestTrue(TEXT("render storage contains authored UVs or Unreal's padded channels"),
		Stored == Authored || Stored == MAX_STATIC_TEXCOORDS) ||
		!Test.TestEqual(TEXT("rendered section count"), Render.Sections.Num(), Sections)) return;
	const auto Indices = Render.IndexBuffer.GetArrayView();
	if (!Test.TestEqual(TEXT("rendered index count"), Indices.Num(), Sections * 3)) return;
	const auto& Positions = Render.VertexBuffers.PositionVertexBuffer;
	for (int32 I = 0; I < Sections; ++I)
	{
		const auto& Section = Render.Sections[I];
		if (!Test.TestEqual(TEXT("rendered triangles per section"), int32(Section.NumTriangles), 1) ||
			!Test.TestTrue(TEXT("valid render section offset"), Section.FirstIndex <= uint32(Indices.Num() - 3))) continue;
		const auto Vertex = [&](int32 Corner) { return Indices[Section.FirstIndex + Corner]; };
		const uint32 Count = FMath::Min(Positions.GetNumVertices(), UV.GetNumVertices());
		if (!Test.TestTrue(TEXT("valid rendered corner indices"), Vertex(0) < Count &&
			Vertex(1) < Count && Vertex(2) < Count)) continue;
		CheckStairTriangle(Test, TEXT("rendered"), I, Width, Authored, Stored,
			[&](int32 Corner) { return Positions.VertexPosition(Vertex(Corner)); },
			[&](int32 Corner, int32 Channel) { return UV.GetVertexUV(Vertex(Corner), Channel); });
	}
}
template<typename FApply>
void CheckLodBounds(FAutomationTestBase& Test, FApply Apply, UStaticMeshComponent& Component)
{
	using BlenditySceneFixture::Stairs;
	const char* LodMesh = R"({"t":"lodmesh","id":42,"level":1})";
	Apply(R"({"t":"lod","id":42,"screen":[0.75,0.25]})");
	Apply(LodMesh, Stairs(1.f, false, false));
	auto* WithLod = Component.GetStaticMesh().Get();
	if (!Test.TestNotNull(TEXT("valid LOD group builds"), WithLod) ||
		!Test.TestEqual(TEXT("valid LOD group builds two levels"), WithLod->GetNumLODs(), 2)) return;

	Test.TestEqual(TEXT("initial LOD1 threshold"), WithLod->GetRenderData()->ScreenSize[1].Default, .75f);
	std::string TooMany = R"({"t":"lod","id":42,"screen":[0.5)";
	for (int32 L = 0; L < MAX_STATIC_MESH_LODS; ++L) TooMany += ",0.25";
	Apply(TooMany + "]}");
	Test.TestTrue(TEXT("oversized LOD group retains the valid native preview"),
		Component.GetStaticMesh().Get() == WithLod);

	Apply(R"({"t":"lodmesh","id":42,"level":1.5})", Stairs(2.f, false, false));
	Apply(R"({"t":"lodmesh","id":42,"level":1e100})", Stairs(2.f, false, false));
	Apply(R"({"t":"lodmesh","id":42,"level":2})", Stairs(2.f, false, false));
	Test.TestTrue(TEXT("invalid LOD indices retain the valid native preview"),
		Component.GetStaticMesh().Get() == WithLod);

	Apply(LodMesh, Stairs(2.f, false, false));
	auto* ReplacedLod = Component.GetStaticMesh().Get();
	if (!Test.TestNotNull(TEXT("LOD1 replacement builds after invalid frames"), ReplacedLod) ||
		!Test.TestEqual(TEXT("replacement retains the valid LOD group"), ReplacedLod->GetNumLODs(), 2)) return;
	Test.TestTrue(TEXT("valid replacement rebuilds"), ReplacedLod != WithLod);
	Test.TestEqual(TEXT("replacement uses the original accepted LOD1 threshold"),
		ReplacedLod->GetRenderData()->ScreenSize[1].Default, .75f);
}
}

bool FBlenditySceneBridgeTest::RunTest(const FString&)
{
	using namespace BlenditySceneFixture;
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("isolated editor world"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
	World->GetCurrentLevel()->bIsVisible = true;

	{
		FBlendityLinkApplier Link(World);
		const auto Apply = [&](std::string Line, const std::vector<uint8_t>& Body = {})
		{
			if (!Body.empty()) Line.insert(Line.size() - 1, R"(,"bin":)" + std::to_string(Body.size()));
			Line += '\n';
			blendity_link::Stream Stream;
			Stream.feed(reinterpret_cast<const uint8_t*>(Line.data()), Line.size());
			if (!Body.empty()) Stream.feed(Body.data(), Body.size());
			blendity_link::Message Message;
			if (TestTrue(TEXT("fixture frame"), Stream.next(Message))) Link.Apply(Message);
			Link.Flush();
		};
		const char* Object = R"({"t":"object","id":42,"kind":"mesh","name":"Stairs","materials":[1,2],"position":[0,0,0],"rotation":[0,0,0,1],"scale":[1,1,1]})";
		const char* Mesh = R"({"t":"mesh","id":42,"topology":9,"verts":6})";
		const char* Delete = R"({"t":"delete","id":42})";
		Apply(Object);
		Apply(R"({"t":"material","key":1,"gltf":{"pbrMetallicRoughness":{"baseColorFactor":[1,0,0,1]}}})");
		Apply(R"({"t":"material","key":2,"gltf":{"pbrMetallicRoughness":{"baseColorFactor":[0,1,0,1]}}})");
		Apply(R"({"t":"collider","id":42,"shape":"box","center":[0,0,0],"size":[1,2,1]})");
		Apply(Mesh, Stairs(1.f));

		auto* Actor = Cast<AStaticMeshActor>(Link.Alive(42));
		auto* Component = Actor ? Actor->GetStaticMeshComponent() : nullptr;
		auto* Initial = Component ? Component->GetStaticMesh().Get() : nullptr;
		if (TestNotNull(TEXT("linked staircase has a mesh"), Initial))
		{
			const auto& LOD = Initial->GetRenderData()->LODResources[0];
			if (TestEqual(TEXT("two sections"), LOD.Sections.Num(), 2))
			{
				TestEqual(TEXT("first section's native material index"), LOD.Sections[0].MaterialIndex, 0);
				TestEqual(TEXT("second section's native material index"), LOD.Sections[1].MaterialIndex, 1);
			}
			CheckStairUVs(*this, *Initial, 2, 1.f, 2);
			TestTrue(TEXT("distinct materials are assigned"), Component->GetMaterial(0) &&
				Component->GetMaterial(1) && Component->GetMaterial(0) != Component->GetMaterial(1));
			UMaterialInterface* Green = Component->GetMaterial(0);

			auto* LocalChild = World->SpawnActor<AStaticMeshActor>();
			LocalChild->GetRootComponent()->SetMobility(EComponentMobility::Movable);
			LocalChild->SetActorLocation(FVector(13, 27, 41));
			const FTransform LocalTransform = LocalChild->GetActorTransform();
			LocalChild->AttachToActor(Actor, FAttachmentTransformRules::KeepWorldTransform);

			auto Broken = Stairs(2.f);
			Broken.pop_back();
			Apply(Mesh, Broken);
			TestTrue(TEXT("truncation retains the last mesh"), Component->GetStaticMesh().Get() == Initial);
			Apply(R"({"t":"delete","id":42,"revision126":{"project":"unknown","revision":"55","op":"delete"}})");
			TestTrue(TEXT("unbound scoped delete cannot fall back to legacy"), Link.Alive(42) == Actor);

			Apply(Mesh, Stairs(2.f, false));
			auto* Updated = Component->GetStaticMesh().Get();
			if (TestNotNull(TEXT("valid replacement"), Updated))
			{
				TestTrue(TEXT("replacement updates geometry in place"), Updated != Initial &&
					Updated->GetBoundingBox().GetSize().Y > 150.f && Link.Alive(42) == Actor);
				CheckStairUVs(*this, *Updated, 1, 2.f, 2);
				TestEqual(TEXT("unused generated material section is retired"), Updated->GetStaticMaterials().Num(), 1);
				TestTrue(TEXT("remaining section keeps its source material"), Component->GetMaterial(0) == Green);
				TestTrue(TEXT("replacement retains current collision"), Updated->GetBodySetup() &&
					Updated->GetBodySetup()->AggGeom.BoxElems.Num() == 1);
			}
			TestTrue(TEXT("mesh swap preserves the local child attachment"), LocalChild->GetAttachParentActor() == Actor);
			Apply(Delete);
			Apply(Delete);
			Apply(Mesh, Stairs(1.f));
			TestNull(TEXT("late mesh does not recreate a deleted actor"), Link.Alive(42));
			TestTrue(TEXT("local child survives in world space"), IsValid(LocalChild) &&
				!LocalChild->GetAttachParentActor() && LocalChild->GetActorTransform().Equals(LocalTransform));

			Apply(Object);
			Apply(Mesh, Stairs(1.f, true, false));
			auto* Restored = Cast<AStaticMeshActor>(Link.Alive(42));
			auto* RestoredMesh = Restored ? Restored->GetStaticMeshComponent()->GetStaticMesh().Get() : nullptr;
			if (TestNotNull(TEXT("legacy replay restores mesh"), RestoredMesh))
			{
				TestTrue(TEXT("legacy replay does not inherit the retired collider"), RestoredMesh->GetBodySetup() &&
					RestoredMesh->GetBodySetup()->AggGeom.BoxElems.IsEmpty());
				CheckStairUVs(*this, *RestoredMesh, 2, 1.f, 1);

				CheckLodBounds(*this, Apply, *Restored->GetStaticMeshComponent());
			}
		}
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}
#endif
