// SPDX-License-Identifier: GPL-2.0-or-later
using UnrealBuildTool;

public class BlendityLiveLink : ModuleRules
{
	public BlendityLiveLink(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// (the engine's own C++ standard: UE 5.8 refuses C++17, task 0295)
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new string[] {
			"Renderer", "RHI", "RenderCore", "AssetRegistry", "Slate", "SlateCore", "UnrealEd", "LevelEditor", "Sockets", "Networking", "MeshDescription",
			"BlendityVolumes", "StaticMeshDescription", "ImageWrapper", "Projects", "ToolMenus", "WorkspaceMenuStructure"
		});
		// (the protocol layer is standard C++: its exceptions-free code needs nothing more)
	}
}
