# SPDX-License-Identifier: GPL-2.0-or-later
"""Create a new build input, without launching the engine or modifying the bridge source."""
import argparse
import json
from pathlib import Path
import shutil

HERE = Path(__file__).resolve().parent
PLUGIN = Path("Plugins/BlendityLiveLink")
MODULE = PLUGIN / "Source/BlendityLiveLink"
DLL = PLUGIN / "Binaries/Win64/UnrealEditor-BlendityLiveLink.dll"


def external(root):
    if not root.is_absolute() or root.resolve() != root:
        raise ValueError("absolute physical scratch path required")
    for p in [root, *root.parents]:
        if (p / ".git").exists() or (p / "Assets").exists() or any(p.glob("*.uproject")):
            raise ValueError("choose scratch outside checkouts and projects")


def edit(file, old, new):
    text = file.read_text(encoding="utf8")
    if text.count(old) != 1:
        raise ValueError(f"unexpected bridge layout in {file.name}: {old}")
    file.write_text(text.replace(old, new), encoding="utf8")


def stage(source, root):
    external(root)
    if not (source / "BlendityLiveLink.uplugin").is_file() or root.is_relative_to(source.resolve()):
        raise ValueError("separate plugin and new scratch directory required")
    root.mkdir()
    (root / "Content").mkdir()
    (root / "Config").mkdir()
    (root / "Config/DefaultEngine.ini").write_text(
        "[DerivedDataCacheGraphs]\nBlendityMeasure=(Local=(Type=FileSystem, "
        "Path=%GAMEDIR%DerivedDataCache, CommandLineOverride=LocalDataCachePath))\n")
    (root / "Source/Lobby").mkdir(parents=True)
    (root / "Lobby.uproject").write_text(json.dumps(dict(FileVersion=3, EngineAssociation="5.8",
        Modules=[dict(Name="Lobby", Type="Runtime", LoadingPhase="Default")],
        Plugins=[dict(Name="BlendityLiveLink", Enabled=True)])))
    for name, kind in (("Lobby", "Game"), ("LobbyEditor", "Editor")):
        (root / f"Source/{name}.Target.cs").write_text(f"""using UnrealBuildTool;
public class {name}Target : TargetRules {{
 public {name}Target(TargetInfo target) : base(target) {{
  Type = TargetType.{kind};
  DefaultBuildSettings = BuildSettingsVersion.V7;
  IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;
  ExtraModuleNames.Add("Lobby");
 }}
}}
""")
    (root / "Source/Lobby/Lobby.Build.cs").write_text("""using UnrealBuildTool;
public class Lobby : ModuleRules {
 public Lobby(ReadOnlyTargetRules target) : base(target) {
  PublicDependencyModuleNames.AddRange(new[]{"Core","CoreUObject","Engine"});
 }
}
""")
    (root / "Source/Lobby/Lobby.cpp").write_text('#include "CoreMinimal.h"\n'
        'IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, Lobby, "Lobby");\n')
    shutil.copytree(source, root / PLUGIN, ignore=shutil.ignore_patterns("Binaries", "Intermediate", "Saved"))
    private = root / MODULE / "Private"
    shutil.copyfile(HERE / "WallFrame.inl", private / "WallFrame.inl")
    edit(root / MODULE / "BlendityLiveLink.Build.cs", '"Renderer",', '"Json", "DerivedDataCache", "Renderer",')
    edit(private / "BlendityLinkApplier.h", "friend struct FBlendityBulk;",
         "friend struct FBlendityBulk;\n\tfriend struct FWallFrame;\n\tuint64 WallRevision = 0;")
    edit(private / "BlendityProjectSync.h", "friend class FBlendityProjectSyncTest;",
         "friend class FBlendityProjectSyncTest;\n\tfriend struct FWallFrame;")
    sync = private / "BlendityProjectSync.cpp"
    edit(sync, 'FPaths::ProjectSavedDir() / TEXT("Blendity126")',
         'FPlatformMisc::GetEnvironmentVariable(TEXT("BLENDITY_UE_RECOVERY")) / TEXT("Blendity126")')
    final = 'if (T == "mesh" && Change.op == "final") MeshReady(Link,Change.id);'
    edit(sync, final, 'if (T == "mesh" && Change.op == "final" && Change.id == 10) '
         'Link.WallRevision = Change.revision;\n\t\t' + final)
    module = private / "BlendityLiveLinkModule.cpp"
    edit(module, '#define LOCTEXT_NAMESPACE', '#include "WallFrame.inl"\n#define LOCTEXT_NAMESPACE')
    edit(module, 'void StartupModule() override', 'FWallFrame Observer;\n\tvoid StartupModule() override')
    edit(module, 'Client.Tick();', 'Observer.Tick(Client);')
    edit(module, 'Client.Shutdown();', 'Observer.Stop();\n\t\tClient.Shutdown();')
    (root / "FrameProbe.json").write_text(json.dumps({"schema": 2, "plugin": source.resolve().as_posix()}))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("root", type=Path)
    args = parser.parse_args()
    stage(args.source, args.root)
    print(args.root / "Lobby.uproject")
