// SPDX-License-Identifier: GPL-2.0-or-later
#include "BlendityLinkApplier.h"
#include "BlendityLinkBulk.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "StaticMeshAttributes.h"
#include "Tests/AutomationEditorCommon.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBlendityBulkTest, "Blendity.LiveLink.Bulk",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBlendityBulkTest::RunTest(const FString&)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("BlendityDisposableMaps")))
	{
		AddInfo(TEXT("Requires generated JoinedBulk fixtures and a disposable project."));
		return true;
	}
	UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
	if (!World) return false;
	FBlendityLinkApplier Link(World);
	return FBlendityBulk::Exercise(Link, World, *this);
}

bool FBlendityBulk::Exercise(FBlendityLinkApplier& Link, UWorld* World, FAutomationTestBase& Test)
{
	const auto Hello = Link.Hello("Unreal");
	for (const char* Name : {"transport=1","assets=1","atlas=1","ack=1","bake127=1"})
		Test.TestTrue(TEXT("bulk feature"), Hello.find(Name) != std::string::npos);
	Link.Session.offer("Unreal", "unreal", {{"transport",1},{"assets",1},{"atlas",1},{"ack",1}});
	auto Run = [&](const TCHAR* Name, const char* Expected) -> bool
	{
		TArray<uint8> Data;
		if (!FFileHelper::LoadFileToArray(Data, *(FPaths::ProjectSavedDir() / TEXT("JoinedBulk") / (FString(Name)+TEXT(".bin")))))
		{
			Test.AddError(FString(TEXT("Missing fixture ")) + Name);
			return false;
		}
		blendity_link::Stream Input, Output;
		blendity_link::Message M;
		for (uint8 B : Data)
		{
			Input.feed(&B, 1);
			if (B == 10 || Input.pending() % 256 == 0)
				while (Input.next(M)) Link.Apply(M);
		}
		while (Input.next(M)) Link.Apply(M);
		Link.Flush();
		Test.TestTrue(Name, !Input.framing_error() && !Input.pending());
		if (!Expected) return Test.TestTrue(Name, Link.Outbound.empty());
		Output.feed(reinterpret_cast<const uint8*>(Link.Outbound.data()), Link.Outbound.size());
		Link.Outbound.clear();
		return Test.TestTrue(Name, Output.next(M) && !Output.pending() && M.type == "ll125_ack" &&
			M.json["status"].str == Expected && M.json["session"].str == "session");
	};
	if (!Run(TEXT("init"), nullptr) || !Run(TEXT("foreign"), nullptr) ||
		!Run(TEXT("unknown"), nullptr)) return false;
	Test.TestTrue(TEXT("invalid bindings and keys never reserve storage"), !Link.Bulk || Link.Bulk->Jobs.empty());
	for (const TCHAR* Case : {TEXT("oversized"), TEXT("brokenrun"), TEXT("gap"), TEXT("wrongowner")})
	{
		if (!Run(Case, "rejected")) return false;
		Test.TestTrue(TEXT("rejection releases staging"), Link.Bulk && Link.Bulk->Jobs.empty() &&
			Link.Bulk->Assets.IsEmpty() && Link.Bulk->Instances.IsEmpty());
	}
	if (!Run(TEXT("partial"), nullptr)) return false;
	Test.TestTrue(TEXT("partial stays invisible"), Link.Bulk && Link.Bulk->Jobs.size() == 1 && Link.Bulk->Instances.IsEmpty());
	if (!Run(TEXT("cancel"), nullptr)) return false;
	Test.TestTrue(TEXT("new sync cancels staging"), !Link.Bulk || Link.Bulk->Jobs.empty());
	if (!Run(TEXT("resume"), "rejected") || !Run(TEXT("resync"), nullptr)) return false;
	if (!Run(TEXT("badcrc"), "rejected") || !Run(TEXT("create"), "applied") ||
		!Run(TEXT("shared"), "applied")) return false;
	auto* First = CastChecked<AStaticMeshActor>(Link.Alive(42));
	auto* Other = CastChecked<AStaticMeshActor>(Link.Alive(43));
	Test.TestTrue(TEXT("material and texture tuple shared"), Link.Bulk->Materials.Num() == 1 &&
		First->GetStaticMeshComponent()->GetMaterial(0) == Other->GetStaticMeshComponent()->GetMaterial(0));
	if (!Run(TEXT("early"), "rejected")) return false;
	blendity_link::Message Delete;
	Delete.type = "delete";
	static constexpr char RemoveOwner[] = R"({"id":43})";
	if (!Test.TestTrue(TEXT("delete fixture decodes"),
		blendity_link::parse_json(RemoveOwner, sizeof(RemoveOwner) - 1, Delete.json))) return false;
	Link.Apply(Delete);
	Link.Apply(Delete);
	Link.Flush();
	const auto* Retiring = Link.Bulk->Instances.Find(43);
	Test.TestTrue(TEXT("deleted owner releases its preview without dropping shared handles"),
		!Link.Alive(43) && Retiring && !Retiring->Mesh.IsValid() && Link.Bulk->Materials.Num() == 1 &&
		First->GetStaticMeshComponent()->GetMaterial(0));
	if (!Run(TEXT("release"), "applied") || !Run(TEXT("atlas"), "applied")) return false;
	const auto* Original = Link.ImportedDescription(First);
	// Reject a corrupt clear before discarding a verified page.
	FJson BadClear;
	static constexpr char Invalid[] = R"({"pages":[],"bindings":[],"corners":[],"clears":["42"],"directLights":[],"bake127":"1"})";
	if (!blendity_link::parse_json(Invalid, sizeof(Invalid)-1, BadClear)) return false;
	Test.TestFalse(TEXT("reject corrupt clear"), Link.Bulk->AtlasDelta(Link, BadClear, nullptr, 0));
	Test.TestTrue(TEXT("preserve previous description"), Original == Link.ImportedDescription(First));
	if (!Test.TestNotNull(TEXT("verified UV2"), Original)) return false;
	const auto UV = FStaticMeshConstAttributes(*Original).GetVertexInstanceUVs();
	Test.TestTrue(TEXT("second channel at first corner"), UV.GetNumChannels() == 2 &&
		UV.Get(FVertexInstanceID(0), 1).Equals(FVector2f(.1f,.9f), .0001f));
	if (!Run(TEXT("replacement"), "rejected") || !Run(TEXT("baduv"), "rejected") || !Run(TEXT("stale"), "rejected") ||
		!Run(TEXT("update"), "applied") || !Run(TEXT("atlas"), "rejected")) return false;
	Test.TestTrue(TEXT("page-only update retains geometry"), Original == Link.ImportedDescription(First));
	GEditor->SelectNone(false, true);
	GEditor->SelectActor(First, true, false);
	FString Report;
	Test.TestTrue(TEXT("inspect committed bitmap"), FBlendityBulk::Inspect(Link, Report));
	Test.AddInfo(Report);
	auto Count = [World]()
	{
		int32 N = 0;
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
			if (!It->HasAnyFlags(RF_Transient)) ++N;
		return N;
	};
	const int32 Before = Count();
	const FString Command = TEXT("Blendity.Mesh.Copy /Game/BlendityStage v1/room/asset/test42 1 room42 preserve classic /Engine/EngineMaterials/DefaultMaterial.DefaultMaterial");
	GEditor->Exec(World, *Command);
	auto Copy = Link.Actions().FindRef(TEXT("Copy selected mesh"));
	Report.Reset();
	const bool Copied = Copy && Copy(Link, Report);
	Test.TestTrue(*Report, Copied);
	if (Copied)
	{
		Test.TestEqual(TEXT("one durable instance"), Count(), Before+1);
		GEditor->UndoTransaction();
		Test.TestEqual(TEXT("one undo restores map"), Count(), Before);
	}
	if (!Run(TEXT("move"), "applied")) return false;
	Test.TestNull(TEXT("old placement unavailable"), Link.ImportedDescription(First));
	if (!Run(TEXT("rebake"), "applied")) return false;
	Test.TestTrue(TEXT("placement-only rebake reuses UV2"), Original == Link.ImportedDescription(First));
	const auto* PreviousGeometry = Link.Meshes.Find(42);
	if (!Test.TestNotNull(TEXT("accepted geometry"), PreviousGeometry)) return false;
	auto ExtraUV = *PreviousGeometry;
	ExtraUV.uvs1.resize(ExtraUV.uvs.size(), .25f);
	Test.TestTrue(TEXT("legacy bulk geometry may omit secondary UVs"),
		Matches(*PreviousGeometry, ExtraUV) && !SameChartAttributes(*PreviousGeometry, ExtraUV));

	blendity_link::Message Replacement;
	Replacement.type = "mesh";
	static constexpr char MeshOwner[] = R"({"id":42})";
	if (!Test.TestTrue(TEXT("replacement fixture decodes"),
		blendity_link::parse_json(MeshOwner, sizeof(MeshOwner) - 1, Replacement.json))) return false;
	Replacement.bin = Link.Bulk->Assets.FindChecked(1)->Bytes;
	const auto Word = [](const uint8* P)
	{
		return uint32(P[0]) | uint32(P[1]) << 8 | uint32(P[2]) << 16 | uint32(P[3]) << 24;
	};
	// The 1099 fixture writes three positions, three float normals, then the indices.
	const size_t Normal = 28 + Word(Replacement.bin.data() + 12) + 36;
	if (!Test.TestTrue(TEXT("replacement fixture has a normal stream"), Normal + 12 <= Replacement.bin.size()))
		return false;
	const uint8 NewNormal[] = {0, 0, 128, 63, 0, 0, 0, 0, 0, 0, 0, 0};
	FMemory::Memcpy(Replacement.bin.data() + Normal, NewNormal, sizeof(NewNormal));
	Link.Apply(Replacement);
	Link.Flush();
	Test.TestNull(TEXT("changed normals discard the old chart"), Link.ImportedDescription(First));
	Test.TestTrue(TEXT("normal-only replacement keeps the bulk material binding"),
		Link.Bulk->Current(Link, 42) && Link.Bulk->Charts.IsEmpty() && Link.Bulk->Pages.IsEmpty());
	if (!Run(TEXT("clear"), "applied")) return false;
	FJson ClearRevision;
	static constexpr char Complete[] = R"({"pages":[],"bindings":[],"corners":[],"clears":["42"],"directLights":[],"bake127":"8044974785570334510"})";
	if (!blendity_link::parse_json(Complete, sizeof(Complete)-1, ClearRevision)) return false;
	Test.TestTrue(TEXT("accept complete clear"), Link.Bulk->AtlasDelta(Link, ClearRevision, nullptr, 0));
	auto* Local = Cast<UMaterialInstanceDynamic>(First->GetStaticMeshComponent()->GetMaterial(0));
	if (!Test.TestNotNull(TEXT("generated preview"), Local)) return false;
	Local->SetVectorParameterValue(TEXT("Color"), FLinearColor::Green);
	if (!Run(TEXT("retire"), "applied")) return false;
	Test.TestTrue(TEXT("local override survives retirement"), First->GetStaticMeshComponent()->GetMaterial(0) == Local &&
		Local->K2_GetVectorParameterValue(TEXT("Color")) == FLinearColor::Green);
	Test.TestTrue(TEXT("retire only supplemental data"), !Link.ImportedDescription(First) &&
		Link.Bulk->Assets.IsEmpty() && Link.Bulk->Materials.IsEmpty() && Link.Alive(42) == First);
	Link.ClearPreviews();
	return true;
}
#endif
