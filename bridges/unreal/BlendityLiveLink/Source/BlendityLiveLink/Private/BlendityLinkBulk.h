// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "BlendityLinkProtocol.h"
#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"
#include <map>
#include <vector>

class FBlendityLinkApplier;
class UMaterialInstanceDynamic;
class UStaticMesh;
struct FMeshDescription;

// All handles belong to one socket and one scene. Never find actors by tags.
struct FBlendityBulk
{
	using FJson = blendity_link::Json;
	using FBytes = std::vector<uint8>;
	struct FJob
	{
		uint64 Revision = 0;
		uint32 Total = 0, Checksum = 0, Running = 0;
		FBytes Data;
	};
	struct FAsset
	{
		std::string Kind;
		FBytes Bytes;
		FJson Template;
		blendity_link::GlbMesh Geometry;
	};
	struct FInstance
	{
		TArray<uint64> Ids;
		TArray<FString> Keys;
		TWeakObjectPtr<UStaticMesh> Mesh;
		FTransform Pose;
		uint64 Placement = 0;
	};
	struct FChart
	{
		uint64 Page = 0, Geometry = 0, Lighting = 0, Placement = 0;
		TSharedPtr<FMeshDescription> Description;
	};
	struct FPage
	{
		FBytes Data, Bitmap;
	};
	std::map<std::string, FJob> Jobs;
	TMap<uint64, TSharedPtr<FAsset>> Assets;
	TMap<int64, FInstance> Instances;
	TMap<FString, TStrongObjectPtr<UMaterialInstanceDynamic>> Materials;
	TMap<uint64, TSharedPtr<FPage>> Pages;
	TMap<int64, FChart> Charts;
	std::string AtlasContent;
	uint64 AssetRevision = 0, AtlasRevision = 0, LastHandle = 0;

	void InvalidateGeometry(int64 Owner);
	void InvalidateChart(int64 Owner);
	void Restore(FBlendityLinkApplier& Link, int64 Owner);
	void Consume(FBlendityLinkApplier& Link, const blendity_link::Message& M);
	bool AssetsDelta(FBlendityLinkApplier& Link, int64 Owner, const FJson& Body);
	bool AtlasDelta(FBlendityLinkApplier& Link, const FJson& Body, const uint8* Data, size_t Size, bool Replay = false);
	static bool SameChartAttributes(const blendity_link::GlbMesh& G, const blendity_link::GlbMesh& Other);
	static bool Matches(const blendity_link::GlbMesh& G, const blendity_link::GlbMesh& Other);
	bool Current(FBlendityLinkApplier& Link, int64 Owner) const;
#if WITH_DEV_AUTOMATION_TESTS
	static bool Exercise(FBlendityLinkApplier& Link, UWorld* World, class FAutomationTestBase& Test);
#endif
	static bool Inspect(FBlendityLinkApplier& Link, FString& Result);
};

namespace BlendityBake
{
bool DecodeBulkPage(const std::vector<uint8>& Page, const std::vector<uint8>& Binding, std::vector<uint8>& Bitmap);
}
