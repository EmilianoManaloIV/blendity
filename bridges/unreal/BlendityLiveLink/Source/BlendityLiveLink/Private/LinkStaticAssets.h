// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "CoreMinimal.h"

class UBodySetup;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
struct FMeshDescription;

namespace BlendityStaticAssets
{
	// Editor game thread only. The receiver validates session, ownership, revision order
	// and chart packing before submission. LOD groups index the same material table.
	struct FRequest
	{
		FString Folder, AssetKey, Revision, ContentId;
		TArray<const FMeshDescription*> Lods;
		TArray<UMaterialInterface*> Materials;
		const UBodySetup* Collision = nullptr;
		bool bNanite = false;
		// Explicit native unwrap for previews without sender UV2. Never use for atlas replay.
		bool bGenerateMissing = false;
		TArray<float> ScreenSizes;
	};

	UStaticMesh* Save(const FRequest& Request, FString& Error);
	bool Bind(UStaticMeshComponent& Target, UStaticMesh& Mesh, FString& Error);
}
