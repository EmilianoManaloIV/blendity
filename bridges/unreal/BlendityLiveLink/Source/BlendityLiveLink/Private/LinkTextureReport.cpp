// SPDX-License-Identifier: GPL-2.0-or-later
#include "BlendityProjectSync.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Texture2D.h"

bool FBlendityProjectSync::TextureReport(FBlendityLinkApplier& Link, FString& Result)
{
	std::string Pair;
	if (!Link.ReadRefreshPair(Pair) || Pair.empty() || !Link.IsCurrent() || Link.IsPlaying() ||
		!Link.bSynchronized || Link.Seen || Link.bNeedsSync || !Link.ProjectSync->Overlays.IsEmpty())
	{
		Result = TEXT("Wait for a paired scene with exact textures.");
		return false;
	}
	Result.Reset();
	TSet<int32> Shown;
	auto AppendMaps = [&](const FJson& Message)
	{
		for (const auto& Map : Message["maps"].obj)
		{
			const auto& Ref = Map.second["texture"];
			if (!blendity_link::project126::owner(Ref) || Ref.num > MAX_int32) continue;
			const int32 Key = int32(Ref.num);
			const auto* Image = Link.Textures.Find(Key);
			if (!Image || !Image->IsValid() || Shown.Contains(Key) || !(*Image)->HasAnyFlags(RF_Transient)) continue;
			const int32 W = (*Image)->GetSizeX(), H = (*Image)->GetSizeY();
			if (W <= 0 || H <= 0 || (*Image)->GetPixelFormat() != PF_B8G8R8A8) continue;
			if (Shown.Num() == 6) return false;
			Shown.Add(Key);
			Result += FString::Printf(TEXT("Texture %d, %d x %d BGRA8, %s, %lld bytes estimated at base level.\n"),
				Key, W, H, (*Image)->SRGB ? TEXT("sRGB") : TEXT("linear"), int64(W) * H * 4);
		}
		return true;
	};
	for (const auto& Entry : Link.Slots)
	{
		auto* Actor = Cast<AStaticMeshActor>(Link.Alive(Entry.Key));
		if (!Actor || !IsValid(Actor->GetStaticMeshComponent()) || !Actor->HasAnyFlags(RF_Transient) || Actor->ActorHasTag(TEXT("BlendityLocalOverride"))) continue;
		for (int32 Slot : Entry.Value)
		{
			const auto* Message = Link.MaterialMsgs.Find(Slot);
			if (!Message || !Link.ProjectSync->OwnsSlot(Link,*Actor->GetStaticMeshComponent(),Entry.Key,Slot)) continue;
			if (!AppendMaps(*Message))
			{
				Result += TEXT("Showing the first six texture copies.");
				return true;
			}
		}
	}
	if (Shown.IsEmpty()) Result = TEXT("No paired BGRA8 texture copies available.");
	return true;
}

namespace
{
const bool TextureReportRegistered = FBlendityLinkApplier::RegisterAction(
	TEXT("Inspect paired texture copies"), &FBlendityProjectSync::TextureReport);
}
