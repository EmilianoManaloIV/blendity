// SPDX-License-Identifier: GPL-2.0-or-later
#include "BlendityProjectSync.h"
#include "BlenditySceneFixture.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "StaticMeshResources.h"
#include "MeshDescription.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlendityProjectSyncTest, "Blendity.LiveLink.ProjectSync126",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBlendityProjectSyncTest::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor,false);
	if (!TestNotNull(TEXT("scratch world"),World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
	World->GetCurrentLevel()->bIsVisible = true;
	{
		FBlendityLinkApplier Link(World);
		FBlendityProjectSync Sync;
		auto Frame = [this](const std::string& Line)
		{
			blendity_link::Message M;
			TestTrue(TEXT("parse"),blendity_link::parse_json(Line.data(),Line.size(),M.json));
			M.type = M.json["t"].str;
			return M;
		};
		Link.Apply(Frame(R"({"t":"material","key":1,"material126":"paint","gltf":{"pbrMetallicRoughness":{"baseColorFactor":[1,1,1,1]}},"maps":{"Base Map":{"texture":7}}})"));
		Link.Apply(Frame(R"({"t":"material","key":2,"gltf":{"pbrMetallicRoughness":{"baseColorFactor":[0,1,0,1]}}})"));
		Link.Apply(Frame(R"({"t":"object","kind":"mesh","id":42,"materials":[1,2],"name":"Proxy test","scale":[1,1,1]})"));
		auto Mesh = Frame(R"({"t":"mesh","id":42,"topology":9,"verts":6})");
		Mesh.bin = BlenditySceneFixture::Stairs(1.f);
		Link.Apply(Mesh);
		auto* Actor = Cast<AStaticMeshActor>(Link.Alive(42));
		auto* Body = Actor ? Actor->GetStaticMeshComponent() : nullptr;
		auto* Before = Body ? Body->GetStaticMesh().Get() : nullptr;
		if (TestNotNull(TEXT("exact baseline"),Before))
		{
			FBlendityProjectSync::FChange Change{42,1,"mesh","preview",{},{}};
			Mesh.bin = BlenditySceneFixture::Stairs(2.f,false);
			auto Prepare = Frame(R"({"t":"mesh","id":42,"topology":9,"verts":6,"meshSource":"mesh_42","instanceMode":"follow","history127":true,"prepare127":true})");
			Prepare.bin = Mesh.bin;
			TestTrue(TEXT("restore preparation"),Sync.Deliver(Link,Prepare,Change));
			TestTrue(TEXT("no live change before commit"),Body->GetStaticMesh().Get() == Before &&
				Body->IsVisible() && Sync.Overlays.IsEmpty());
			auto Guarded = Frame(R"({"t":"mesh","id":42,"topology":9,"verts":6,"meshSource":"mesh_42","instanceMode":"follow","history127":true,"guard127":true})");
			Guarded.bin = Mesh.bin;
			auto Final = Change;
			Final.op = "final";
			Actor->Tags.Add(TEXT("BlendityLocalOverride"));
			bool bUnchanged = false;
			TestFalse(TEXT("new local override refuses restore"), Sync.Deliver(Link,Guarded,Final,&bUnchanged));
			TestTrue(TEXT("definite refusal preserves original"), bUnchanged && Body->GetStaticMesh().Get() == Before);
			Actor->Tags.Remove(TEXT("BlendityLocalOverride"));
			Prepare.bin.pop_back();
			TestFalse(TEXT("invalid restore preparation"),Sync.Deliver(Link,Prepare,Change));
			TestTrue(TEXT("proxy"),Sync.Deliver(Link,Mesh,Change));
			TestTrue(TEXT("original physics mesh"),Body->GetStaticMesh().Get() == Before && !Body->IsVisible());
			auto Proxy = Sync.Overlays.FindRef(42).Preview;
			TestTrue(TEXT("no proxy collision"),Proxy.IsValid() && !Proxy->IsCollisionEnabled());
			Sync.Reset();
			TestTrue(TEXT("disconnect restores"),Body->IsVisible() && Sync.Overlays.IsEmpty());
			Change.op = "final";
			Mesh.bin.pop_back();
			TestFalse(TEXT("truncated"),Sync.Deliver(Link,Mesh,Change));
			TestTrue(TEXT("preserved"),Body->GetStaticMesh().Get() == Before);
			Mesh.bin = BlenditySceneFixture::Container(R"({"asset":{"version":"2.0"},"meshes":[]})",{});
			TestFalse(TEXT("reject empty GLB"),Sync.Deliver(Link,Mesh,Change));
			Mesh.bin = BlenditySceneFixture::Stairs(3.f);
			Link.Apply(Frame(R"({"t":"object","kind":"mesh","id":42,"materials":[1],"scale":[1,1,1]})"));
			TestFalse(TEXT("invalid section binding"),Sync.Deliver(Link,Mesh,Change));
			TestTrue(TEXT("invalid replacements retain exact"),Body->GetStaticMesh().Get() == Before);
			Link.Apply(Frame(R"({"t":"object","kind":"mesh","id":42,"materials":[1,2],"scale":[1,1,1]})"));
			TestTrue(TEXT("exact"),Sync.Deliver(Link,Mesh,Change));
			auto* After = Body->GetStaticMesh().Get();
			TestTrue(TEXT("independent authored UVs"),After && After != Before && After->GetMeshDescription(0) &&
				After->GetMeshDescription(0)->GetNumUVElementChannels() == 2);
			if (After && After->GetRenderData() && After->GetRenderData()->LODResources.Num())
			{
				const int32 Count = int32(After->GetRenderData()->LODResources[0].VertexBuffers.StaticMeshVertexBuffer.GetNumTexCoords());
				TestTrue(TEXT("authored or padded UV storage"),Count == 2 || Count == MAX_STATIC_TEXCOORDS);
			}
			else AddError(TEXT("Missing exact render data"));

			auto Image = Frame(R"({"t":"texture","key":7,"width":1,"height":1,"non_color":false,"format":"png","hash":"3c11f256d7768538"})");
			Image.bin = {137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,1,0,0,0,1,8,6,0,0,0,31,21,
				196,137,0,0,0,13,73,68,65,84,120,156,99,248,207,192,240,31,0,5,0,1,255,137,153,61,29,
				0,0,0,0,73,69,78,68,174,66,96,130};
			Change = {42,2,"map_5_paint_Base_Map","preview","paint","Base_Map"};
			auto* Green = Body->GetMaterial(0);
			auto* White = Body->GetMaterial(1);
			Body->SetMaterial(1,Green);
			TestFalse(TEXT("local replacement stays visible"),Sync.Deliver(Link,Image,Change));
			Change.op = "final";
			TestFalse(TEXT("refuse local replacement"),Sync.Deliver(Link,Image,Change));
			TestTrue(TEXT("unmodified local slot"),Body->GetMaterial(1) == Green);
			Body->SetMaterial(1,White);
			Change.op = "preview";
			TestTrue(TEXT("preview map"),Sync.Deliver(Link,Image,Change));
			TestTrue(TEXT("preview preserves exact"),White && White == Body->GetMaterial(1));
			Change.op = "final";
			TestTrue(TEXT("exact map"),Sync.Deliver(Link,Image,Change));
			TestTrue(TEXT("reversed slot assignment"),Body->GetMaterial(0) == Green &&
				Body->GetMaterial(1) && Body->GetMaterial(1) != White && Body->IsVisible());
			auto BoundTexture = [&]() {
				auto* Material = Cast<UMaterialInstanceDynamic>(Body->GetMaterial(1));
				return Material ? Cast<UTexture2D>(Material->K2_GetTextureParameterValue(TEXT("BaseMap"))) : nullptr;
			};
			if (auto* First = BoundTexture())
			{
				const auto Default = First->Filter;
				First->Filter = Default == TF_Nearest ? TF_Bilinear : TF_Nearest;
				auto Mode = Frame(R"({"import_mode":"automatic"})");
				Image.json.obj.push_back(Mode.json.obj.front());
				TestTrue(TEXT("automatic preserves sampler"),Sync.Deliver(Link,Image,Change) &&
					BoundTexture() && BoundTexture()->Filter == First->Filter);
				Image.json.obj.back().second.str = "enforce";
				TestTrue(TEXT("enforce restores sampler"),Sync.Deliver(Link,Image,Change) &&
					BoundTexture() && BoundTexture()->Filter == Default);
				auto* ExactTexture = BoundTexture();
				Image.json.obj.back().second.str = "export_only";
				TestTrue(TEXT("export only keeps binding"),Sync.Deliver(Link,Image,Change) &&
					ExactTexture && BoundTexture() == ExactTexture);
			}
			else AddError(TEXT("Missing paired texture"));
			Sync.Reset();
		}
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}
#endif
