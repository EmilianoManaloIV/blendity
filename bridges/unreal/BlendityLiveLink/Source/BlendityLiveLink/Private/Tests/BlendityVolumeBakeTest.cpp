// SPDX-License-Identifier: GPL-2.0-or-later
#include "BlendityLinkApplier.h"
#include "BlendityVolumeGroup.h"
#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlendityVolumeBakeTest, "Blendity.LiveLink.VolumeBake",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBlendityVolumeBakeTest::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
	World->GetCurrentLevel()->bIsVisible = true;
	FBlendityLinkApplier Applier(World);
	blendity_link::Stream Stream;
	const auto Apply = [&](const std::string& Line)
	{
		const std::string Frame = Line + "\n";
		Stream.feed(reinterpret_cast<const uint8_t*>(Frame.data()), Frame.size());
		blendity_link::Message Message;
		if (TestTrue(TEXT("frame decoded"), Stream.next(Message) && !Message.type.empty()))
			Applier.Apply(Message);
	};
	const auto SendGroup = [&](const char* Seq, const char* Name)
	{
		Apply(std::string(R"({"t":"vg1","op":"set","group":"18446744073709551615","seq":")") + Seq +
			R"(","index":0,"count":1,"name":")" + Name +
			R"(","enabled":true,"priority":0,"weight":1,"distance":0,"transition":0,"mask":4294967295,"actors":true,"cameras":true,"listeners":true,"color":[1,0,0,1],"profiles":["42"],"effects":[{"id":"42","label":"Hall","purpose":"audio","version":1,"key":"hall","fields":{"gain":{"type":"number","value":0.5}}}],"members":[{"id":"31","owner":"4","part":"0","source":"0","enabled":true,"shape":"box","local":[1,0,0,0,0,1,0,0,0,0,1,0,1,2,3,1],"half":[1,2,3]}]})");
	};
	const auto PreviewCount = [&]()
	{
		int32 Count = 0;
		for (AActor* Actor : World->GetCurrentLevel()->Actors)
			if (IsValid(Actor) && Actor->bIsEditorOnlyActor && Actor->ActorHasTag(FName(TEXT("BlendityVolumePreview"))))
				++Count;
		return Count;
	};

	Apply(R"({"t":"object","id":4,"name":"Owner","kind":"mesh","position":[-1,0,0],"rotation":[0,0,0,1],"scale":[1,1,1]})");
	SendGroup("1", "Hall");
	Applier.Flush();
	TestEqual(TEXT("one transient preview"), PreviewCount(), 1);
	TestEqual(TEXT("bake one group"), Applier.BakeVolumes(), 1);

	ABlendityVolumeGroup* Baked = nullptr;
	for (AActor* Actor : World->GetCurrentLevel()->Actors)
		if (auto* Volume = Cast<ABlendityVolumeGroup>(Actor))
			Baked = Volume;
	if (TestNotNull(TEXT("runtime group exists"), Baked))
	{
		TestFalse(TEXT("baked actor persists"), Baked->HasAnyFlags(RF_Transient) || Baked->bIsEditorOnlyActor);
		TestEqual(TEXT("full decimal ID"), Baked->GroupId, FString(TEXT("18446744073709551615")));
		if (TestEqual(TEXT("one member"), Baked->Members.Num(), 1))
		{
			const auto& Member = Baked->Members[0];
			TestNull(TEXT("baked member has no link actor reference"), Member.SourceActor.Get());
			TestEqual(TEXT("native axes, owner offset and centimetres"), Member.Local.GetTranslation(), FVector(300, 200, 200));
			TestEqual(TEXT("box dimensions follow Unreal axes"), Member.Half, FVector(300, 100, 200));
		}
		Baked->LocalBindings.AddDefaulted_GetRef().Key = TEXT("hall");
		SendGroup("2", "Renamed Hall");
		TestEqual(TEXT("update one group"), Applier.BakeVolumes(), 1);
		TestEqual(TEXT("same actor renamed"), Baked->GetActorLabel(), FString(TEXT("Renamed Hall")));
		TestEqual(TEXT("local binding retained"), Baked->LocalBindings.Num(), 1);
		int32 Count = 0;
		for (AActor* Actor : World->GetCurrentLevel()->Actors)
			if (IsValid(Cast<ABlendityVolumeGroup>(Actor))) ++Count;
		TestEqual(TEXT("no duplicate baked actor"), Count, 1);

		// Resolve just one trigger from a compound, then invalidate its source. A lost
		// reference must remove the preview without silently editing the level.
		Apply(R"({"t":"colliderSet","v":2,"id":4,"seq":"1","op":"set","motion":"static","source":"7","parts":[{"part":"8","trigger":true,"material":"","layer":0,"mask":7,"shape":"sphere","center":[0,0,0],"rotation":[0,0,0,1],"radius":1},{"part":"9","trigger":true,"material":"","layer":0,"mask":7,"shape":"sphere","center":[0,0,2],"rotation":[0,0,0,1],"radius":2}]})");
		Apply(R"({"t":"vg1","op":"set","group":"18446744073709551615","seq":"3","index":0,"count":1,"name":"Trigger","enabled":true,"priority":0,"weight":1,"distance":0,"transition":0,"mask":7,"actors":true,"cameras":false,"listeners":false,"color":[1,0,0,1],"profiles":[],"effects":[],"members":[{"id":"31","owner":"4","part":"9","source":"7","enabled":true,"shape":"part"}]})");
		Applier.Flush();
		TestEqual(TEXT("bake selected trigger"), Applier.BakeVolumes(), 1);
		if (TestEqual(TEXT("exact subset"), Baked->Members.Num(), 1))
		{
			TestEqual(TEXT("second part"), Baked->Members[0].PartId, FString(TEXT("9")));
			TestEqual(TEXT("sphere radius in cm"), Baked->Members[0].Radius, 200.f);
		}
		Apply(R"({"t":"colliderSet","v":2,"id":4,"seq":"2","op":"remove"})");
		Applier.Flush();
		TestEqual(TEXT("lost source clears preview"), PreviewCount(), 0);
		TestEqual(TEXT("saved actor unchanged on lost source"), Baked->Members.Num(), 1);

		Apply(R"({"t":"vg1","op":"remove","group":"18446744073709551615","seq":"4"})");
		Applier.Flush();
		TestEqual(TEXT("retirement clears preview"), PreviewCount(), 0);
		TestTrue(TEXT("retirement is applied by explicit bake"), Baked->bEnabled);
		TestEqual(TEXT("retirement updates the original group"), Applier.BakeVolumes(), 1);
		TestTrue(TEXT("baked retirement clears generated geometry and effects"), !Baked->bEnabled && Baked->Members.IsEmpty() && Baked->Effects.IsEmpty());
		TestEqual(TEXT("retired actor still has its local binding"), Baked->LocalBindings.Num(), 1);
	}
	SendGroup("5", "Hall Restored");
	Applier.Flush();
	TestEqual(TEXT("preview restored"), PreviewCount(), 1);
	Apply(R"({"t":"delete","id":4})");
	Apply(R"({"t":"delete","id":4})");
	Applier.Flush();
	TestEqual(TEXT("owner deletion retires its transient volume"), PreviewCount(), 0);
	TestEqual(TEXT("missing owner cannot rebake an unresolved group"), Applier.BakeVolumes(), 0);
	if (IsValid(Baked))
		TestTrue(TEXT("saved group retirement and local binding remain intact"),
			!Baked->bEnabled && Baked->Members.IsEmpty() && Baked->LocalBindings.Num() == 1);
	Apply(R"({"t":"object","id":4,"name":"Owner","kind":"mesh","position":[-1,0,0],"rotation":[0,0,0,1],"scale":[1,1,1]})");
	TestEqual(TEXT("numeric ID reuse does not revive a stale group"), PreviewCount(), 0);
	SendGroup("6", "Hall Resynced");
	Applier.Flush();
	TestEqual(TEXT("authoritative replay recreates the preview"), PreviewCount(), 1);
	Applier.ClearVolumePreviews();
	TestEqual(TEXT("disconnect removes previews"), PreviewCount(), 0);
	TestEqual(TEXT("disconnect clears bake input"), Applier.BakeVolumes(), 0);

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
