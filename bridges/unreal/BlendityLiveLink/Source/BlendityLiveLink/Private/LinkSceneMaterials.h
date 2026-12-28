// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "CoreMinimal.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;

namespace BlenditySurface
{
	bool SaveInstances(const FString& Folder, TMap<UMaterialInstanceDynamic*, UMaterialInterface*>& Instances,
		FString& Error);
}
