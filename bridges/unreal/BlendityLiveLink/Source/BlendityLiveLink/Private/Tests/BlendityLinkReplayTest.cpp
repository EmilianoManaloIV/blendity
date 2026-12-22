// SPDX-License-Identifier: GPL-2.0-or-later
// The Unreal bridge's replay test (task 0277): the recorded Live Link session (Resources/livelink_stream.bin, or the
// repository's tests/fixtures one) through the protocol and the applier into a new editor world.
//   Session Frontend > Automation > Blendity.LiveLink.Replay, or
//   UnrealEditor-Cmd <project> -ExecCmds="Automation RunTests Blendity.LiveLink.Replay; Quit" -unattended -nullrhi
#include "BlendityLinkApplier.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshResources.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Engine/Engine.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlendityLinkReplayTest, "Blendity.LiveLink.Replay",
								 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBlendityLinkReplayTest::RunTest(const FString&)
{
	const FString Base = IPluginManager::Get().FindPlugin(TEXT("BlendityLiveLink"))->GetBaseDir();
	FString Path = FPaths::Combine(Base, TEXT("Resources"), TEXT("livelink_stream.bin"));
	if (!FPaths::FileExists(Path))
		Path = FPaths::Combine(Base, TEXT("../../.."), TEXT("tests"), TEXT("fixtures"), TEXT("livelink_stream.bin"));  // (bridges/unreal/BlendityLiveLink in the repository)
	TArray<uint8> Data;
	if (!TestTrue(TEXT("the recorded session read"), FFileHelper::LoadFileToArray(Data, *Path)))
		return false;
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);  // (as an editor world has: deleting an actor asks for it)
	FBlendityLinkApplier Applier(World);
	blendity_link::Stream S;
	S.feed(Data.GetData(), Data.Num());
	blendity_link::Message M;
	int32 N = 0;
	int64 CrateId = 0;
	blendity_link::Message CrateMesh;
	while (S.next(M))
	{
		if (M.type == "object" && M.json["name"].string() == "Crate") CrateId = M.json["id"].id();
		if (M.type == "mesh" && M.json["id"].id() == CrateId) CrateMesh = M;
		Applier.Apply(M);
		N++;
	}
	Applier.Flush();  // (round 380: what LOD and collider messages changed, once - as the client does each tick)
	TestTrue(FString::Printf(TEXT("the stream framed whole (%d messages)"), N), N > 20 && S.pending() == 0);
	for (const TCHAR* Want : {TEXT("Main Camera"), TEXT("Directional Light"), TEXT("Plane"), TEXT("Box"), TEXT("Rig"), TEXT("Upper"), TEXT("Lower")})
		TestNotNull(FString::Printf(TEXT("the object %s"), Want), Applier.FindByName(Want));
	TestNull(TEXT("the deleted Sphere gone"), Applier.FindByName(TEXT("Sphere")));
	AStaticMeshActor* Box = Cast<AStaticMeshActor>(Applier.FindByName(TEXT("Box")));
	if (TestNotNull(TEXT("the Box"), Box))
	{
		// Blendity (1, 2, 3) -> glTF (-1, 2, 3) -> Unreal (300, 100, 200) cm
		TestTrue(FString::Printf(TEXT("the Box at %s"), *Box->GetActorLocation().ToString()), Box->GetActorLocation().Equals(FVector(300, 100, 200), 1e-3));
		TestNotNull(TEXT("the Box has a mesh"), Box->GetStaticMeshComponent()->GetStaticMesh().Get());
		/* Round 377: the Base Map from its PNG bytes (a 4x4 checker) on the Box's material. */
		UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(Box->GetStaticMeshComponent()->GetMaterial(0));
		UTexture* BaseMap = nullptr;
		TestTrue(TEXT("the Base Map came from its bytes"), Mid && Mid->GetTextureParameterValue(FName(TEXT("BaseMap")), BaseMap) && BaseMap && Cast<UTexture2D>(BaseMap) &&
		                                                  Cast<UTexture2D>(BaseMap)->GetSizeX() == 4);
	}
	/* Round 380: the crate's three LODs and its box collider, 1 x 2 x 1 m (Unreal: 100 x 100 x 200 cm), centred -0.1 m in
	 * glTF's X (Unreal's Y: +10 cm, as -100x). */
	AStaticMeshActor* Crate = Cast<AStaticMeshActor>(Applier.FindByName(TEXT("Crate")));
	if (TestNotNull(TEXT("the Crate"), Crate))
	{
		UStaticMesh* Mesh = Crate->GetStaticMeshComponent()->GetStaticMesh().Get();
		TestTrue(FString::Printf(TEXT("the Crate's LODs: %d"), Mesh ? Mesh->GetNumLODs() : 0), Mesh && Mesh->GetNumLODs() == 3);
		if (Mesh && Mesh->GetRenderData() && Mesh->GetNumLODs() == 3)
			TestTrue(TEXT("LOD 1 from half the screen"), FMath::IsNearlyEqual(Mesh->GetRenderData()->ScreenSize[1].Default, 0.5f, 1e-5f));
		// One-sided mesh collision rejects rays arriving from the back. Verify each
		// front faces outward in the actual render buffer used to cook the collider.
		if (Mesh && Mesh->GetRenderData() && Mesh->GetNumLODs() > 0)
		{
			const auto& Lod = Mesh->GetRenderData()->LODResources[0];
			const auto& Positions = Lod.VertexBuffers.PositionVertexBuffer;
			const auto Indices = Lod.IndexBuffer.GetArrayView();
			int32 Outward = 0;
			for (int32 I = 0; I + 2 < Indices.Num(); I += 3)
			{
				const FVector3f A = Positions.VertexPosition(Indices[I]);
				const FVector3f B = Positions.VertexPosition(Indices[I + 1]);
				const FVector3f C = Positions.VertexPosition(Indices[I + 2]);
				const FVector3f Front = FVector3f::CrossProduct(C - A, B - A);
				const FVector3f Normal = Lod.VertexBuffers.StaticMeshVertexBuffer.VertexTangentZ(Indices[I]);
				if (FVector3f::DotProduct(Front, Normal) > 0.f) ++Outward;
			}
			TestTrue(TEXT("Crate triangle fronts agree with imported normals"), Outward > 0 && Outward * 3 == Indices.Num());
		}
		UBodySetup* Body = Mesh ? Mesh->GetBodySetup() : nullptr;
		const FKBoxElem* Box2 = Body && Body->AggGeom.BoxElems.Num() == 1 ? &Body->AggGeom.BoxElems[0] : nullptr;
		TestTrue(TEXT("the Crate's box collider"), Box2 && FMath::IsNearlyEqual(Box2->Z, 200.0, 1e-3) && FMath::IsNearlyEqual(Box2->X, 100.0, 1e-3) &&
		                                             Box2->Center.Equals(FVector(0, 10, 0), 1e-3));
		if (Body && TestTrue(TEXT("Crate wire ID"), CrateId > 0))
		{
			// 0868: the two uprights leave a gap. The upper bar turns local Z into +Y in Unreal.
			const std::string Left = R"({"part":"18446744073709551615","shape":"box","center":[-1,1,0],"size":[0.2,2,0.4],"rotation":[0,0,0,1],"radius":0,"height":0})";
			const std::string Right = R"({"part":"2","shape":"box","center":[1,1,0],"size":[0.2,2,0.4],"rotation":[0,0,0,1],"radius":0,"height":0})";
			const std::string Top = R"({"part":"3","shape":"box","center":[0,2.2,0],"size":[0.2,2,0.4],"rotation":[0,0,0.70710678,0.70710678],"radius":0,"height":0})";
			const std::string Door = Left + "," + Right + "," + Top;
			auto Deliver = [&](FBlendityLinkApplier& Target, const std::string& Type, const std::string& Fields) {
				blendity_link::Message Packet;
				Packet.type = Type;
				const std::string Text = "{\"id\":" + std::to_string(CrateId) + "," + Fields + "}";
				if (TestTrue(TEXT("parse fixture"), blendity_link::parse_json(Text.data(), Text.size(), Packet.json)))
				{
					Target.Apply(Packet);
					Target.Flush();
				}
			};
			auto Snapshot = [&](const std::string& Parts) {
				Deliver(Applier, "collider", "\"shape\":\"none\",\"parts\":[" + Parts + "]");
			};
			Deliver(Applier, "collider", "\"shape\":\"none\"");
			TestTrue(TEXT("no implicit collision after removing the last explicit collider"),
				Crate->GetStaticMeshComponent()->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
			Deliver(Applier, "collider", "\"shape\":\"mesh\"");
			TestTrue(TEXT("explicit mesh enables triangle collision"),
				Crate->GetStaticMeshComponent()->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics &&
				Body->CollisionTraceFlag == CTF_UseComplexAsSimple);
			FKSphereElem Manual(5.f);
			Manual.SetName(FName(TEXT("Manual")));
			Manual.Center = FVector(400, 400, 400);
			Body->AggGeom.SphereElems.Add(Manual);
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				Snapshot(Door);
				TestTrue(TEXT("the primitive doorway does not use render triangles"),
					Body->CollisionTraceFlag == CTF_UseSimpleAsComplex &&
					Crate->GetStaticMeshComponent()->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics);
				const auto& Boxes = Body->AggGeom.BoxElems;
				TestTrue(TEXT("replay replaces the whole crate with an open doorway"), Boxes.Num() == 3 &&
					Boxes[0].GetName() == FName(TEXT("BlendityLink:18446744073709551615")) &&
					Boxes[0].Center.Equals(FVector(0, 100, 100), 0.001) && Boxes[1].Center.Equals(FVector(0, -100, 100), 0.001) &&
					FMath::Abs(Boxes[0].X - 40.f) < 0.001f && FMath::Abs(Boxes[0].Y - 20.f) < 0.001f &&
					FMath::Abs(Boxes[0].Z - 200.f) < 0.001f && Boxes[2].Rotation.RotateVector(FVector::UpVector).Equals(FVector::RightVector, 0.001));
			}
			const std::string Tube = R"({"part":"2","shape":"capsule","center":[2,1,0],"size":[0,0,0],"rotation":[0,0,0.70710678,0.70710678],"radius":0.2,"height":2})";
			const std::string Ball = R"({"part":"4","shape":"sphere","center":[0,1,0],"size":[0,0,0],"rotation":[0,0,0,1],"radius":0.3,"height":0})";
			auto LargeSet = [](const std::string& Box) {
				std::string Result;
				for (int32 PartIndex = 1; PartIndex <= 156; ++PartIndex)
				{
					if (PartIndex > 1) Result += ",";
					Result += R"({"part":")" + std::to_string(PartIndex) + Box.substr(Box.find(R"(","shape")"));
				}
				return Result;
			};
			Snapshot(LargeSet(Right));
			TestTrue(TEXT("legacy compound keeps all 156 boxes"), Body->AggGeom.BoxElems.Num() == 156);
			Snapshot(Tube + "," + Ball);
			const auto& Tubes = Body->AggGeom.SphylElems;
			TestTrue(TEXT("edit and remove parts"), Body->AggGeom.BoxElems.Num() == 0 && Tubes.Num() == 1 &&
				Tubes[0].GetName() == FName(TEXT("BlendityLink:2")) && Tubes[0].Center.Equals(FVector(0, -200, 100), 0.001) &&
				FMath::Abs(Tubes[0].Length - 160.f) < 0.001f && Tubes[0].Rotation.RotateVector(FVector::UpVector).Equals(FVector::RightVector, 0.001) &&
				Body->AggGeom.SphereElems.Num() == 2 && FMath::Abs(Body->AggGeom.SphereElems[1].Radius - 30.f) < 0.001f);
			Snapshot(Left + "," + Left);
			TestTrue(TEXT("invalid snapshot clears all generated primitives"), Body->AggGeom.BoxElems.Num() == 0 &&
				Body->AggGeom.SphylElems.Num() == 0 && Body->AggGeom.SphereElems.Num() == 1);
			Snapshot(Door);
			Deliver(Applier, "collider", R"("shape":"box","center":[0,1,0],"size":[3,2,1],"parts":null)");
			TestTrue(TEXT("null parts retire the doorway without a blocking box"), Body->AggGeom.BoxElems.Num() == 0 &&
				Body->AggGeom.SphereElems.Num() == 1 && Body->AggGeom.SphereElems[0].GetName() == FName(TEXT("Manual")));
			Snapshot(Door);
			FBlendityLinkApplier Reconnected(World);
			Deliver(Reconnected, "object", R"("name":"Crate","kind":"mesh","hasCollider":false,"position":[0,0,0],"rotation":[0,0,0,1],"scale":[1,1,1])");
			TestTrue(TEXT("offline removal keeps manual collision"), Body->AggGeom.BoxElems.Num() == 0 &&
				Crate->GetStaticMeshComponent()->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics &&
				Body->AggGeom.SphereElems.Num() == 1 && Body->AggGeom.SphereElems[0].GetName() == FName(TEXT("Manual")));
			Reconnected.Apply(CrateMesh);
			Reconnected.Flush();
			UStaticMesh* Updated = Crate->GetStaticMeshComponent()->GetStaticMesh().Get();
			UBodySetup* Rebuilt = Updated ? Updated->GetBodySetup() : nullptr;
			TestTrue(TEXT("full mesh sync retains the manual sphere"), Updated != Mesh && Rebuilt &&
				Rebuilt->AggGeom.BoxElems.Num() == 0 && Rebuilt->AggGeom.SphereElems.Num() == 1 &&
				Rebuilt->AggGeom.SphereElems[0].GetName() == FName(TEXT("Manual")));
			// 0964: reset sequence numbers on sync and replay a reflected owner at double scale.
			const std::string Beam = R"({"part":"1","shape":"box","center":[1,2,3],"rotation":[0,0,0.70710678,0.70710678],"size":[1,2,3],"material":"","layer":1,"mask":5,"trigger":false})";
			const std::string Piece = R"({"part":"2","shape":"hull","center":[1,2,3],"rotation":[0,0,0.70710678,0.70710678],"vertices":[[0,0,0],[1,0,0],[0,1,0],[0,0,1]],"triangles":[[0,2,1],[0,1,3],[0,3,2],[1,2,3]],"material":"","layer":1,"mask":5,"trigger":false})";
			const std::string Sensor = R"({"part":"3","shape":"sphere","center":[0,0,0],"rotation":[0,0,0,1],"radius":0.5,"material":"","layer":2,"mask":2,"trigger":true})";
			auto SetParts = [&](int32 Seq, const std::string& Parts) {
				Deliver(Reconnected, "colliderSet", R"("t":"colliderSet","v":2,"op":"set","seq":")" + std::to_string(Seq) +
					R"(","source":"11","motion":"static","parts":[)" + Parts + "]");
			};
			auto RemoveParts = [&](int32 Seq) {
				Deliver(Reconnected, "colliderSet", R"("t":"colliderSet","v":2,"op":"remove","seq":")" + std::to_string(Seq) + "\"");
			};
			auto* Component = Crate->GetStaticMeshComponent();
			auto CurrentBody = [&]() -> UBodySetup* {
				auto* CurrentMesh = Component->GetStaticMesh().Get();
				return CurrentMesh ? CurrentMesh->GetBodySetup() : nullptr;
			};
			const auto OriginalChannel = Component->GetCollisionObjectType();
			const auto OriginalResponse = Component->GetCollisionResponseToChannel(ECC_WorldDynamic);
			const bool bOriginalOverlap = Component->GetGenerateOverlapEvents();
			SetParts(19, LargeSet(Beam));
			auto* LargeBody = CurrentBody();
			TestTrue(TEXT("AC2 keeps the final box of a large set"), LargeBody && LargeBody->AggGeom.BoxElems.Num() == 156 &&
				LargeBody->AggGeom.BoxElems.Last().GetName() == FName(TEXT("BlendityLink:156")));
			SetParts(20, Sensor);
			TestTrue(TEXT("the sensor replaces every box"), CurrentBody() && CurrentBody()->AggGeom.BoxElems.IsEmpty());
			TestTrue(TEXT("sensor overlaps dynamic bodies only"), Component->GetCollisionObjectType() == ECC_Pawn &&
				Component->GetGenerateOverlapEvents() && Component->GetCollisionResponseToChannel(ECC_WorldDynamic) == ECR_Overlap &&
				Component->GetCollisionResponseToChannel(ECC_WorldStatic) == ECR_Ignore);
			Deliver(Reconnected, "sync", R"("playing":false)");
			Deliver(Reconnected, "object", R"("name":"Crate","kind":"mesh","hasCollider":true,"position":[0,0,0],"rotation":[0,0,0,1],"scale":[-2,2,2])");
			SetParts(1, Beam + "," + Piece);
			Reconnected.Apply(CrateMesh);
			Reconnected.Flush();
			auto* Other = Box ? Box->GetStaticMeshComponent() : nullptr;
			auto* OtherMesh = Other ? Other->GetStaticMesh().Get() : nullptr;
			auto* OtherBody = OtherMesh ? OtherMesh->GetBodySetup() : nullptr;
			const int32 OtherCount = OtherBody ? OtherBody->AggGeom.GetElementCount() : 0;
			const auto OtherChannel = Other ? Other->GetCollisionObjectType() : ECC_MAX;
			auto* Fresh = CurrentBody();
			if (TestTrue(TEXT("full replay installs both parts"), Fresh && Fresh->AggGeom.BoxElems.Num() == 1 &&
				Fresh->AggGeom.ConvexElems.Num() == 1))
			{
				const auto& Bar = Fresh->AggGeom.BoxElems[0];
				TestTrue(TEXT("mirrored beam keeps local dimensions and rotates before owner scale"),
					FMath::Abs(Bar.X - 300.f) < 0.001f && FMath::Abs(Bar.Y - 100.f) < 0.001f && FMath::Abs(Bar.Z - 200.f) < 0.001f &&
					Crate->GetActorTransform().TransformPosition(Bar.Center).Equals(FVector(600,200,400), 0.001) &&
					Crate->GetActorTransform().TransformVector(Bar.Rotation.RotateVector(FVector::UpVector)).Equals(FVector(0,-2,0), 0.001));
				const auto& Points = Fresh->AggGeom.ConvexElems[0].VertexData;
				TestTrue(TEXT("rotated tetrahedron keeps its local corners"), Points.Num() == 4 &&
					Points.ContainsByPredicate([](const FVector& V) { return V.Equals(FVector(300,0,200), 0.001); }) &&
					Points.ContainsByPredicate([](const FVector& V) { return V.Equals(FVector(400,-100,200), 0.001); }));
			}
			TestTrue(TEXT("solid blocks static and pawn only"), Component->GetCollisionObjectType() == ECC_WorldDynamic &&
				Component->GetCollisionResponseToChannel(ECC_WorldStatic) == ECR_Block &&
				Component->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block &&
				Component->GetCollisionResponseToChannel(ECC_WorldDynamic) == ECR_Ignore);
			Deliver(Reconnected, "transform", R"("position":[0,0,0],"rotation":[0,0,0,1],"scale":[-2,1,2])");
			TestTrue(TEXT("nonuniform scale suspends linked collision"), CurrentBody() &&
				CurrentBody()->AggGeom.GetElementCount() == 1 && Component->GetCollisionObjectType() == OriginalChannel);
			Deliver(Reconnected, "transform", R"("position":[0,0,0],"rotation":[0,0,0,1],"scale":[-2,2,2])");
			TestTrue(TEXT("uniform mirror restores accepted snapshot without a new sequence"), CurrentBody() &&
				CurrentBody()->AggGeom.BoxElems.Num() == 1 && CurrentBody()->AggGeom.ConvexElems.Num() == 1 &&
				Component->GetCollisionObjectType() == ECC_WorldDynamic);
			SetParts(10, Sensor);
			RemoveParts(9);
			auto* Active = CurrentBody();
			TestTrue(TEXT("older removal leaves replacement sensor active"), Active && Active->AggGeom.SphereElems.Num() == 2 &&
				Active->AggGeom.BoxElems.Num() == 0 && Active->AggGeom.ConvexElems.Num() == 0 &&
				Component->GetCollisionResponseToChannel(ECC_WorldDynamic) == ECR_Overlap);
			auto OnlyManual = [&]() {
				auto* Now = CurrentBody();
				return Now && Now->AggGeom.GetElementCount() == 1 && Now->AggGeom.SphereElems.Num() == 1 &&
					Now->AggGeom.SphereElems[0].GetName() == FName(TEXT("Manual"));
			};
			SetParts(11, Beam + "," + Sensor);
			TestTrue(TEXT("mixed set retires all linked shapes"), OnlyManual());
			SetParts(12, Beam + "," + Piece);
			TestTrue(TEXT("supported set recovers after rejection"), CurrentBody() && CurrentBody()->AggGeom.ConvexElems.Num() == 1);
			std::string Flat = Piece;
			Flat.replace(Flat.find("[0,0,1]"), 7, "[1,1,0]");
			SetParts(13, Beam + "," + Flat);
			TestTrue(TEXT("flat convex piece rejects the whole set"), OnlyManual());
			SetParts(14, Sensor);
			RemoveParts(15);
			TestTrue(TEXT("removal restores manual collision and original responses"), OnlyManual() &&
				Component->GetCollisionObjectType() == OriginalChannel &&
				Component->GetCollisionResponseToChannel(ECC_WorldDynamic) == OriginalResponse &&
				Component->GetGenerateOverlapEvents() == bOriginalOverlap);
			TestTrue(TEXT("crate refresh leaves Box alone"), OtherMesh && Other->GetStaticMesh().Get() == OtherMesh &&
				OtherMesh->GetBodySetup() == OtherBody && (!OtherBody || OtherBody->AggGeom.GetElementCount() == OtherCount) &&
				Other->GetCollisionObjectType() == OtherChannel);
		}
	}
	/* Round 376: the look - fog from 5 m, half a stop up, Bloom 0.8 and a Vignette 0.3. */
	if (AExponentialHeightFog* Fg = Cast<AExponentialHeightFog>(Applier.GetFog()))
		TestTrue(TEXT("the fog starts at 5 m"), FMath::IsNearlyEqual(Fg->GetComponent()->StartDistance, 500.0f, 1e-2f) && Fg->GetComponent()->IsVisible());
	else
		AddError(TEXT("no fog"));
	if (APostProcessVolume* V = Cast<APostProcessVolume>(Applier.GetPost()))
		TestTrue(TEXT("the exposure, Bloom and Vignette"), V->bUnbound && FMath::IsNearlyEqual(V->Settings.AutoExposureBias, 0.5f, 1e-4f) &&
		                                                    FMath::IsNearlyEqual(V->Settings.BloomIntensity, 0.8f, 1e-4f) && FMath::IsNearlyEqual(V->Settings.VignetteIntensity, 0.3f, 1e-4f));
	else
		AddError(TEXT("no post-process volume"));
	TestNotNull(TEXT("the sky light"), Applier.GetSky());
	{  // (a reconnect: a new applier takes the look's actors back instead of making more - review 376)
		FBlendityLinkApplier Again(World);
		TestTrue(TEXT("the look's actors adopted on reconnect"), Again.GetSky() == Applier.GetSky() && Again.GetFog() == Applier.GetFog() && Again.GetPost() == Applier.GetPost());
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
