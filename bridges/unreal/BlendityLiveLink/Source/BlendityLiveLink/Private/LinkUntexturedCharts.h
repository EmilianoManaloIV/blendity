// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "StaticMeshAttributes.h"

namespace BlendityStaticAssets
{
// The GLB reader supplies constant UV0 for untextured geometry. Unreal can
// repack charts but cannot recover area from that channel. Project independent
// faces on the build copy, keeping shared corners and all material UVs intact.
inline bool ProjectFace(FMeshDescription& Desc, FTriangleID Triangle, TSet<FTriangleID>& Done,
	int32 Cell, int32 Grid, int32 Resolution)
{
	const auto First = Desc.GetTriangleVertexInstances(Triangle);
	FTriangleID Partner = Triangle;
	int32 Shared = 0;
	int32 Tip = 0;
	for (int32 I = 0; I < 3; ++I)
	{
		const auto Adjacent = Desc.GetVertexInstanceConnectedTriangleIDs(First[I]);
		if (Adjacent.Num() == 1)
		{
			Tip = I;
			continue;
		}
		if (Adjacent.Num() != 2) return false;
		const auto Other = Adjacent[0] == Triangle ? Adjacent[1] : Adjacent[0];
		if (Partner != Triangle && Partner != Other) return false;
		Partner = Other;
		++Shared;
	}
	if (Shared != 0 && Shared != 2) return false;

	FVertexInstanceID Corners[4] = {First[(Tip + 1) % 3], First[(Tip + 2) % 3], First[Tip], First[Tip]};
	if (Shared)
	{
		for (FVertexInstanceID V : Desc.GetTriangleVertexInstances(Partner))
			if (V != Corners[0] && V != Corners[1]) Corners[3] = V;
		if (Desc.GetNumVertexInstanceConnectedTriangles(Corners[3]) != 1) return false;
	}
	const int32 Count = Shared ? 4 : 3;
	FStaticMeshAttributes Attributes(Desc);
	const auto Positions = Attributes.GetVertexPositions();
	FVector3d Points[4];
	for (int32 I = 0; I < Count; ++I)
		Points[I] = FVector3d(Positions[Desc.GetVertexInstanceVertex(Corners[I])]);
	const auto Normal = FVector3d::CrossProduct(Points[1] - Points[0], Points[2] - Points[0]).GetAbs();
	const int32 Drop = Normal.X >= Normal.Y && Normal.X >= Normal.Z ? 0 : (Normal.Y >= Normal.Z ? 1 : 2);
	FVector2d Plane[4];
	FVector2d Low(0, 0), High(0, 0);
	for (int32 I = 0; I < Count; ++I)
	{
		const auto Delta = Points[I] - Points[0];
		Plane[I] = FVector2d(Delta[(Drop + 1) % 3], Delta[(Drop + 2) % 3]);
		Low.X = FMath::Min(Low.X, Plane[I].X);
		Low.Y = FMath::Min(Low.Y, Plane[I].Y);
		High.X = FMath::Max(High.X, Plane[I].X);
		High.Y = FMath::Max(High.Y, Plane[I].Y);
	}
	const double Span = FMath::Max(High.X - Low.X, High.Y - Low.Y);
	if (!(Span > 0)) return false;
	const double Width = double(Resolution) / Grid;
	const FVector2d Origin((Cell % Grid) * Width + 2, (Cell / Grid) * Width + 2);
	FVector2f Chart[4];
	for (int32 I = 0; I < Count; ++I)
		Chart[I] = FVector2f((Origin + (Plane[I] - Low) * ((Width - 4) / Span)) / double(Resolution));

	// Test the actual float coordinates. A pair must straddle the common
	// edge, and each triangle needs at least a texel of minimum altitude.
	auto Side = [&](int32 I)
	{
		const auto A = Chart[1] - Chart[0], B = Chart[I] - Chart[0];
		const float Area = A.X * B.Y - A.Y * B.X;
		const float Longest = FMath::Max3(A.Size(), B.Size(), (B - A).Size());
		return FMath::Abs(Area) * Resolution >= Longest ? Area : 0.0f;
	};
	if (Side(2) == 0 || (Shared && Side(2) * Side(3) >= 0)) return false;
	auto UV = Attributes.GetVertexInstanceUVs();
	for (int32 I = 0; I < Count; ++I) UV.Set(Corners[I], 1, Chart[I]);
	Done.Add(Triangle);
	Done.Add(Partner);
	return true;
}

inline bool PrepareUntexturedCharts(FMeshDescription& Desc, int32& Resolution)
{
	FStaticMeshAttributes Attributes(Desc);
	auto UV = Attributes.GetVertexInstanceUVs();
	if (UV.GetNumChannels() != 1) return true;
	TOptional<FVector2f> Seed;
	for (FVertexInstanceID V : Desc.VertexInstances().GetElementIDs())
	{
		if (!Seed.IsSet()) Seed = UV.Get(V, 0);
		else if (UV.Get(V, 0) != Seed.GetValue()) return true; // Keep the standard native repacker.
	}

	const int32 Count = Desc.Triangles().Num();
	if (!Count || Count > 128 * 128) return false;
	const int32 Grid = FMath::CeilToInt(FMath::Sqrt(double(Count)));
	int32 Size = 64;
	while (Size < Grid * 16) Size *= 2;
	UV.SetNumChannels(2);
	TSet<FTriangleID> Done;
	int32 Cell = 0;
	for (FTriangleID Triangle : Desc.Triangles().GetElementIDs())
	{
		if (Done.Contains(Triangle)) continue;
		if (!ProjectFace(Desc, Triangle, Done, Cell++, Grid, Size)) return false;
	}
	Resolution = FMath::Max(Resolution, Size);
	return Done.Num() == Count;
}
}
