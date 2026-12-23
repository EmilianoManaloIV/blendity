// SPDX-License-Identifier: GPL-2.0-or-later
using UnrealBuildTool;

public class BlendityVolumes : ModuleRules
{
	public BlendityVolumes(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new[] { "ProceduralMeshComponent", "Json" });
	}
}
