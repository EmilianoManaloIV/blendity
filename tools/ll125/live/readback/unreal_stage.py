# SPDX-License-Identifier: GPL-2.0-or-later
"""Hook a freshly copied 1130 sandbox before stage.json is sealed."""
from pathlib import Path

HERE = Path(__file__).resolve().parent
LIGHT = """
namespace BlendityLighting {
AActor* JoinedEmitter(const FBlendityLinkApplier& Link, int64 Id)
{
    const FGroups* State = nullptr;
    for (const auto& Entry : Sessions())
        if (Entry.Key == &Link) State = &Entry.Value;
    const FBatch* Batch = State ? State->Find(GroupKey("lights", Id)) : nullptr;
    return Batch && Batch->Actors.Num() == 1 ? Batch->Actors[0].Get() : nullptr;
}
}
"""


def stage(base):
    base = base.resolve()
    module = base / "Live/Plugins/BlendityLiveLink/Source/BlendityLiveLink"
    private = module / "Private"
    if (base / "stage.json").exists() or not (base / "Live/Lobby.uproject").is_file():
        raise ValueError("expected unsealed 1130 scratch copy")
    changes = {}

    def edit(path, before, after):
        target = base / path
        if target not in changes:
            if not target.resolve().is_relative_to(base.resolve()):
                raise ValueError("outside scratch")
            changes[target] = target.read_text(encoding="utf-8")
        text = changes[target]
        if text.count(before) != 1:
            raise ValueError(f"readback anchor changed in {target}: {before}")
        changes[target] = text.replace(before, after)

    edit(module / "BlendityLiveLink.Build.cs", '"Renderer",', '"Json", "Renderer",')
    edit(private / "BlendityLinkApplier.h", "friend struct FBlendityBulk;",
         "friend struct FBlendityBulk;\n\tfriend struct FJoinedReadback;")
    edit(private / "LinkLighting.cpp", "} // namespace BlendityLighting",
         "} // namespace BlendityLighting\n" + LIGHT)
    probe = private / "HubObserve.cpp"
    edit(probe, "static FAutoConsoleCommand JoinedObserve",
         (HERE / "unreal_native.inl").read_text() + "\nstatic FAutoConsoleCommand JoinedObserve")
    edit(probe, "static bool Started", "static FJoinedReadback Readback;\n    static bool Started")
    edit(probe, "Started = Client.ConnectTo", "Readback.Prepare();\n        Started = Client.ConnectTo")
    edit(probe, "Client.Tick();", "Client.Tick();\n    ++Readback.Ticks;")
    if "const auto Row =" in changes[probe]:
        edit(probe, "const auto Row =", "FString Row =")
    edit(probe, "if (FFileHelper::SaveStringToFile(Row,",
         "if (!Readback.Append(Row, *App, Box, Client.Messages)) return;\n    if (FFileHelper::SaveStringToFile(Row,")
    edit(probe, 'TEXT("unreal%d.json")', 'TEXT("unreal-native%d.json")')
    edit("ue.py", "def tick(delta):", (HERE / "unreal_export.py").read_text() + "\n\ndef tick(delta):")
    edit("ue.py", 'world, "Blendity.JoinedProbe")',
         'world, "Blendity.JoinedProbe")\n    publish_unreal(root)')
    for target, text in changes.items():
        target.write_text(text, encoding="utf-8")
