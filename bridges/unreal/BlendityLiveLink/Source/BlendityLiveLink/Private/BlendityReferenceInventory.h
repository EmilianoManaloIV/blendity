// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "CoreMinimal.h"

class AStaticMeshActor;
class FBlendityLinkApplier;

namespace BlendityReferences
{
	// Geometry-only R2 row. Scope and revision come from the bound connection.
	bool Read(AStaticMeshActor& Actor, FString& Row);
	// Editor game thread, synchronous non-mutating visitor. Even a successful
	// walk is Partial in R6. A skipped actor never proves a native deletion.
	bool Visit(FBlendityLinkApplier& Link, TFunctionRef<bool(const FString&)> Visitor);
}
