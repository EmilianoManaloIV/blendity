// SPDX-License-Identifier: GPL-2.0-or-later
#include "BlendityLinkBulk.h"
#include "BlendityLinkApplier.h"
#include "BlendityLinkSnapshot.h"
#include "Editor.h"
#include "Engine/Selection.h"
#include "Engine/StaticMeshActor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "StaticMeshAttributes.h"
#include <algorithm>
#include <array>
#include <map>

namespace BlendityCornerStream
{
using blendity_link::GlbMesh;
using FBytes = FBlendityBulk::FBytes;
uint32 Word(const uint8* P)
{
	return uint32(P[0]) | uint32(P[1]) << 8 | uint32(P[2]) << 16 | uint32(P[3]) << 24;
}

uint64 Id(const uint8* P)
{
	return Word(P) | (uint64(Word(P + 4)) << 32);
}

using FFace = std::array<int, 3>;
// Match by source vertex IDs, not by coincident positions. Split every
// triangle corner so a seam never writes UV2 through a shared UV0 vertex.
bool Corners(const GlbMesh& G, const FBytes& Data, GlbMesh& Split, TArray<FVector2f>& UV)
{
	std::map<FFace, std::array<FVector2f, 3>> Faces;
	std::map<uint32, int> Loops;
	if (Data.empty() || Data.size() % 84 || Data.size() > 28 * 3072) return false;
	for (size_t I = 0; I < Data.size(); I += 84)
	{
		FFace Face;
		std::array<FVector2f, 3> Points;
		for (int J = 0; J < 3; ++J)
		{
			const uint8* P = Data.data() + I + J * 28;
			uint32 Vertex = Word(P), Loop = Word(P + 4);
			if (Vertex > MAX_int32 || Loops.emplace(Loop, int(Vertex)).first->second != int(Vertex)) return false;
			float F[5];
			for (int K = 0; K < 5; ++K)
			{
				uint32 Bits = Word(P + 8 + K * 4);
				if ((Bits & 0x7f800000u) == 0x7f800000u) return false;
				FMemory::Memcpy(&F[K], &Bits, 4);
			}
			if (F[3] < 0 || F[3] > 1 || F[4] < 0 || F[4] > 1) return false;
			const FVector Position(F[2]*100., F[0]*100., F[1]*100.);
			auto It = std::find(G.vertex_of.begin(), G.vertex_of.end(), int(Vertex));
			if (It == G.vertex_of.end()) return false;
			const auto& V = G.positions[It - G.vertex_of.begin()];
			if (!Position.Equals(FVector(V.x,V.y,V.z), .001)) return false;
			Face[J] = Vertex;
			Points[J] = FVector2f(F[3], 1.f-F[4]);
		}
		if (FMath::Abs(FVector2f::CrossProduct(Points[1]-Points[0], Points[2]-Points[0])) <= 1.e-12f) return false;
		std::sort(Face.begin(), Face.end());
		if (Face[0] == Face[1] || Face[1] == Face[2]) return false;
		std::array<FVector2f, 3> Ordered;
		for (int J = 0; J < 3; ++J)
		{
			int Vertex = int(Word(Data.data()+I+28*J));
			Ordered[std::find(Face.begin(), Face.end(), Vertex)-Face.begin()] = Points[J];
		}
		if (!Faces.emplace(Face, Ordered).second) return false;
	}
	Split.slots = G.slots;
	for (const auto& Section : G.sections)
	{
		auto& Tris = Split.sections.emplace_back();
		for (size_t I = 0; I < Section.size(); I += 3)
		{
			FFace Face;
			for (int J = 0; J < 3; ++J) Face[J] = G.vertex_of[Section[I+J]];
			std::sort(Face.begin(), Face.end());
			auto It = Faces.find(Face);
			if (It == Faces.end()) return false;
			for (int J = 0; J < 3; ++J)
			{
				const int V = Section[I+J];
				Tris.push_back(int(Split.positions.size()));
				Split.positions.push_back(G.positions[V]);
				Split.normals.push_back(G.normals[V]);
				Split.uvs.push_back(G.uvs[2*V]);
				Split.uvs.push_back(G.uvs[2*V+1]);
				UV.Add(It->second[std::find(Face.begin(), Face.end(), G.vertex_of[V])-Face.begin()]);
			}
			Faces.erase(It);
		}
	}
	return Faces.empty();
}
}

bool FBlendityBulk::AtlasDelta(FBlendityLinkApplier& Link, const FJson& Body, const uint8* Data, size_t Size, bool Replay)
{
	using namespace BlendityCornerStream;
	using blendity_return::revision;
	auto Next = Charts;
	const bool Complete = Body.has("bake127");
	auto NextPages = Pages;
	if (Complete) NextPages.Reset();
	TMap<uint64, FBytes> Incoming, Bindings, Streams;
	size_t Remaining = Size;
	auto Read = [&](const char* Field, const char* Name, TMap<uint64, FBytes>& Items)
	{
		if (Body[Field].type != FJson::Arr) return false;
		for (const auto& Record : Body[Field].arr)
		{
			uint64 Key = revision(Record[Name].str);
			const auto& N = Record["size"];
			if (!Key || Items.Contains(Key) || !N.integer_token || N.num < 1 || N.num > Remaining) return false;
			Items.Add(Key, FBytes(Data, Data+size_t(N.num)));
			Data += size_t(N.num);
			Remaining -= size_t(N.num);
		}
		return true;
	};
	if (!Read("pages","id",Incoming) || !Read("bindings","owner",Bindings) ||
		!Read("corners","owner",Streams) || Remaining || Body["clears"].type != FJson::Arr ||
		Body["directLights"].type != FJson::Arr) return false;
	if (Complete)
	{
		if (Bindings.Num() != Streams.Num() || (Bindings.IsEmpty() && (Body["clears"].arr.empty() || !Body["directLights"].arr.empty()))) return false;
		uint64 Hash = 14695981039346656037ULL;
		auto Feed = [&](uint64 Value)
		{
			for (int I = 0; I < 8; ++I) Hash = (Hash ^ uint8(Value >> (8 * I))) * 1099511628211ULL;
		};
		for (const auto* Group : {&Incoming, &Bindings, &Streams})
		{
			TArray<uint64> Keys;
			Group->GetKeys(Keys);
			Keys.Sort();
			Feed(Keys.Num());
			for (uint64 Key : Keys)
			{
				const auto& Bytes = Group->FindChecked(Key);
				Feed(Key);
				Feed(Bytes.size());
				if (Group != &Incoming)
					for (uint8 Byte : Bytes) Hash = (Hash ^ Byte) * 1099511628211ULL;
				else if (Replay && (!Pages.Contains(Key) || Pages[Key]->Data != Bytes)) return false;
			}
		}
		for (const char* Field : {"clears", "directLights"})
		{
			TSet<uint64> Seen;
			Feed(Body[Field].arr.size());
			for (const auto& Item : Body[Field].arr)
			{
				const uint64 Key = revision(Item.str);
				if (!Key || Seen.Contains(Key)) return false;
				Seen.Add(Key);
				Feed(Key);
			}
		}
		if (std::to_string(Hash) != Body["bake127"].str) return false;
		if (Replay) return true;
	}
	for (const auto& Clear : Body["clears"].arr)
	{
		uint64 Owner = revision(Clear.str);
		if (!Owner || Owner > MAX_int64 || Bindings.Contains(Owner)) return false;
		Next.Remove(Owner);
	}
	for (auto& Pair : Incoming)
	{
		if (Complete && (Pair.Value.size() < 48 ||
			bool(Word(Pair.Value.data()+12) & 4) != !Body["directLights"].arr.empty())) return false;
		if (auto* Cached = NextPages.Find(Pair.Key))
		{
			if ((*Cached)->Data != Pair.Value) return false;
			continue;
		}
		auto Page = MakeShared<FPage>();
		Page->Data = MoveTemp(Pair.Value);
		NextPages.Add(Pair.Key, Page);
	}
	for (const auto& Pair : Bindings)
	{
		const int64 Owner = int64(Pair.Key);
		const auto& Bytes = Pair.Value;
		if (Owner <= 0 || Bytes.size() != 56 || !Current(Link, Owner)) return false;
		FChart Chart;
		Chart.Page = Id(Bytes.data()+4);
		Chart.Geometry = Id(Bytes.data()+12);
		Chart.Placement = Id(Bytes.data()+20);
		Chart.Lighting = Id(Bytes.data()+28);
		auto* Page = NextPages.Find(Chart.Page);
		if (!Page || Chart.Placement != Instances[Owner].Placement ||
			!BlendityBake::DecodeBulkPage((*Page)->Data, Bytes, (*Page)->Bitmap)) return false;
		if (auto* Stream = Streams.Find(Pair.Key))
		{
			GlbMesh Split;
			TArray<FVector2f> UV;
			if (!Corners(*Link.Meshes.Find(Owner), *Stream, Split, UV)) return false;
			Chart.Description = MakeShared<FMeshDescription>();
			Link.FillDescription(Split, *Chart.Description);
			FStaticMeshAttributes Attributes(*Chart.Description);
			auto Channels = Attributes.GetVertexInstanceUVs();
			Channels.SetNumChannels(2);
			// Apply BAB1 placement in bottom-left coordinates before flipping V.
			float ST[4];
			FMemory::Memcpy(ST, Bytes.data()+40, sizeof(ST));
			for (int I = 0; I < UV.Num(); ++I)
			{
				const FVector2f Placed(UV[I].X * ST[0] + ST[2], 1.f - ((1.f - UV[I].Y) * ST[1] + ST[3]));
				Channels.Set(FVertexInstanceID(I), 1, Placed);
			}
			Streams.Remove(Pair.Key);
		}
		else
		{
			auto* Old = Charts.Find(Owner);
			if (!Old || Old->Geometry != Chart.Geometry) return false;
			Chart.Description = Old->Description;
		}
		Next.Add(Owner, MoveTemp(Chart));
	}
	if (!Streams.IsEmpty() || (Complete && Next.Num() != Bindings.Num())) return false;
	TSet<uint64> Used;
	uint64 Lighting = 0;
	for (const auto& Pair : Next)
	{
		if (!Current(Link, Pair.Key) || (Lighting && Lighting != Pair.Value.Lighting)) return false;
		Lighting = Pair.Value.Lighting;
		Used.Add(Pair.Value.Page);
	}
	size_t Bytes = 0;
	for (auto It = NextPages.CreateIterator(); It; ++It)
	{
		if (!Used.Contains(It.Key()))
		{
			if (Incoming.Contains(It.Key())) return false;
			It.RemoveCurrent();
		}
		else
		{
			if (It.Value()->Bitmap.empty()) return false;
			Bytes += It.Value()->Data.size();
		}
	}
	if (Bytes > (64u << 20)) return false;
	Pages = MoveTemp(NextPages);
	Charts = MoveTemp(Next);
	return true;
}

bool FBlendityBulk::Inspect(FBlendityLinkApplier& Link, FString& Result)
{
	TArray<AActor*> Selection;
	GEditor->GetSelectedActors()->GetSelectedObjects<AActor>(Selection);
	auto* Owner = Selection.Num() == 1 ? Link.GetObjects().FindKey(TWeakObjectPtr<AActor>(Selection[0])) : nullptr;
	auto* Chart = Owner && Link.Bulk && Link.Bulk->Current(Link, *Owner) ? Link.Bulk->Charts.Find(*Owner) : nullptr;
	if (!Chart || Chart->Placement != Link.Bulk->Instances[*Owner].Placement)
	{
		Result = TEXT("Select a current preview with an imported RGB atlas.");
		return false;
	}
	const auto& Image = Link.Bulk->Pages[Chart->Page]->Bitmap;
	const FString Path = FPaths::ProjectSavedDir() / TEXT("BlendityAtlas") / (FGuid::NewGuid().ToString() + TEXT(".bmp"));
	if (!FFileHelper::SaveArrayToFile(TArrayView<const uint8>(Image.data(), int32(Image.size())), *Path)) return false;
	Result = TEXT("RGB page inspection only. No native GI changed. ") + FPaths::ConvertRelativePathToFull(Path);
	return true;
}

static const bool RegisteredBulkInspection = FBlendityLinkApplier::RegisterAction(TEXT("Inspect selected RGB atlas"), FBlendityBulk::Inspect);
