// SPDX-License-Identifier: GPL-2.0-or-later
#include "BlendityVolumeGroup.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlendityPinnedVolumeTest, "Blendity.LiveLink.PinnedVolumes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBlendityPinnedVolumeTest::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
	auto* Group = World->SpawnActor<ABlendityVolumeGroup>();
	if (TestNotNull(TEXT("volume actor"), Group))
	{
		Group->GroupId = TEXT("12");
		auto& Audio = Group->Effects.AddDefaulted_GetRef();
		Audio.ProfileId = TEXT("42");
		Audio.Purpose = TEXT("audio");
		Audio.Key = TEXT("hall");
		Audio.FieldsJson = TEXT(R"({"gain":{"type":"number","value":0.5}})");
		TestTrue(TEXT("approve local profile"), Group->PinEffect(Audio.ProfileId));
		TestFalse(TEXT("duplicate approval"), Group->PinEffect(Audio.ProfileId));
		TestTrue(TEXT("exact profile"), Group->MatchesApproval(Audio));
		TestFalse(TEXT("missing listener"), Group->IsEffectBound(Audio));
		auto Changed = Audio;
		Changed.FieldsJson.ReplaceInline(TEXT("0.5"), TEXT("0.6"));
		TestFalse(TEXT("rebaked gain requires approval"), Group->MatchesApproval(Changed));
		Changed = Audio;
		Changed.Key = TEXT("Hall");
		TestFalse(TEXT("case is significant"), Group->MatchesApproval(Changed));
		Group->PinnedEffects[0].bEnabled = false;
		TestFalse(TEXT("local disable"), Group->MatchesApproval(Audio));
		Group->PinnedEffects[0].bEnabled = true;
		const auto Copy = Group->PinnedEffects[0];
		Group->PinnedEffects.Add(Copy);
		TestFalse(TEXT("ambiguous pins"), Group->MatchesApproval(Audio));
		Group->PinnedEffects.Pop();
		using Recipient = ABlendityVolumeGroup::ERecipient;
		Recipient Route;
		TestTrue(TEXT("listener mix"), Group->Adapter(TEXT("audio"), Route) == &Group->OnAudio && Route == Recipient::Listener);
		TestTrue(TEXT("camera weather"), Group->Adapter(TEXT("environment"), Route) == &Group->OnWeather && Route == Recipient::Camera);
		TestTrue(TEXT("camera water"), Group->Adapter(TEXT("water"), Route) == &Group->OnWater && Route == Recipient::Camera);
		TestTrue(TEXT("actor streaming"), Group->Adapter(TEXT("streaming"), Route) == &Group->OnStreaming && Route == Recipient::Actor);
		TestTrue(TEXT("actor navigation"), Group->Adapter(TEXT("navigation"), Route) == &Group->OnNavigation && Route == Recipient::Actor);
		auto* Box = NewObject<UBoxComponent>(Group);
		Group->Proxies.Add(Box);
		Group->UpdateCollision();
		Group->SetCellLoaded(false);
		Group->UpdateCollision();
		TestEqual(TEXT("unloaded query mask"), Group->ActiveMask, 0);
		TestTrue(TEXT("retire proxy"), Box->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
		Group->SetCellLoaded(true);
		Group->UpdateCollision();
		TestEqual(TEXT("loaded query mask"), Group->ActiveMask, Group->Mask);
		TestTrue(TEXT("query-only proxy"), Box->GetCollisionEnabled() == ECollisionEnabled::QueryOnly);
		blendity_volume::Visit Visit;
		TestTrue(TEXT("resume without a fresh enter"),
			Visit.advance(1, 1, 0, 0, 1, Group->bRestoreOccupancy) == blendity_volume::Change::Stay);
		TestTrue(TEXT("withdraw approval"), Group->UnpinEffect(Audio.ProfileId));
		TestFalse(TEXT("no legacy fallback"), Group->MatchesApproval(Audio));
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}
#endif
