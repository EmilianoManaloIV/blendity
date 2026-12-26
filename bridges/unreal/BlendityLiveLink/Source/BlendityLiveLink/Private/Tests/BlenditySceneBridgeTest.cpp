// SPDX-License-Identifier: GPL-2.0-or-later
#include "BlenditySceneFixture.h"
#include "BlendityLinkApplier.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshResources.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlenditySceneBridgeTest, "Blendity.LiveLink.SceneBridge",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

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
			const auto& UV = LOD.VertexBuffers.StaticMeshVertexBuffer;
			if (TestEqual(TEXT("two UV channels"), (int32)UV.GetNumTexCoords(), 2))
			{
				bool bIndependent = false;
				for (uint32 Vertex = 0; Vertex < UV.GetNumVertices(); ++Vertex)
					bIndependent |= UV.GetVertexUV(Vertex, 0).Equals(FVector2f::ZeroVector) &&
						UV.GetVertexUV(Vertex, 1).Equals(FVector2f(.125f, .25f));
				TestTrue(TEXT("independent UV1 survives the native build"), bIndependent);
			}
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
				TestEqual(TEXT("legacy UV0 stays a single channel"),
					(int32)RestoredMesh->GetRenderData()->LODResources[0].VertexBuffers.StaticMeshVertexBuffer.GetNumTexCoords(), 1);
			}
		}
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}
#endif
