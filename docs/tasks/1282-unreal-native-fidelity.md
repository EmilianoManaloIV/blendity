# 1282 Unreal native UV and staged material fidelity

- **Status:** in review
- **Authorization:** Hub follow-up to 1206 and 1207 on 8d3fffd3 after UE 5.8 BuildPlugin passed.
- **Requirements:** R-04, R-06, R-11, Q-03 through Q-06
- **Decisions:** Existing ADR 0123, ADR 0212. No wire change.

## Native failures

Hub uecheck/native.log lines 2017–18 records eight render UV channels for both the two-channel staircase and UV0-only replay. Hub uecheck/stage2.log line 1841 rejects the generated mesh before map save. A zero TestExit cannot establish acceptance.

## Acceptance

1. Preserve exact one/two source channels in BlendityLinkApplier.cpp. Distinguish UE fast-build buffer storage from authored channel count. In Private/Tests/BlenditySceneBridgeTest.cpp assert every transmitted corner UV against positions in both source and native render data, including legacy replay. Check unused channels for stale data where padded. No count-only or single-corner substitutes.
2. In LinkStaticAssets.cpp correct native LOD material preservation for Stage1207. Preserve two material paths, named slots, both base indices and lower section 0 assigned to material 1, current and original maps. Report specific mismatches. Never overwrite local edits or weaken fingerprint and conflict checks.
3. Keep saved map and fresh-process Reopen1207 assertions. Verify scene, stage and reopen via Hub UE window only. Inspect actual automation results for failures. Include focused CPU regression and run independent tests, changelog and diff checks.

4. Bound native preview LOD counts and indices before storing inbound groups or meshes. Oversized, fractional and out-of-range values must leave the last valid preview and its screen thresholds intact.

## Files and checks

Only bridges/unreal, tests/artist126/unreal, this spec and changelog.d/1282-unreal-native-fidelity.md. No engine launches or existing project edits. Record reviewer and native rerun requirements.

## Implementation and evidence

- UE 5.8 Engine/Source/Runtime/Engine/Private/StaticMesh.cpp, UStaticMesh::BuildFromMeshDescription, copies authored UVs into the build vertices. Engine/Source/Runtime/Engine/Private/Rendering/StaticMeshVertexBuffer.cpp, FStaticMeshVertexBuffer::Init, builds a view without using the requested channel count. Engine/Source/Runtime/Engine/Public/Components.h, MakeConstMeshBuildVertexView, exposes all eight channels. FStaticMeshAttributes::Register sets a zero default for vertex instance UVs. BuildPreviewMesh commits exact source descriptions and grows only the vertex instance UV attribute during the UE 5.8 build. Rebuild and deforms share that path.
- UE 5.8 StaticMesh.cpp, UStaticMesh::SetNumSourceModels, seeds new LODs with reduction from a previous custom LOD. Engine/Source/Developer/MeshBuilder/Private/StaticMeshBuilder.cpp, FStaticMeshBuilder::Build, uses these settings and may remap reduced sections. LinkStaticAssets::Build resets reduction for every authored LOD and checks render, current and original section assignments. Reuse still requires its fingerprint and the original request identity.
- Clang C++17 scene and lighting suite passed 120 checks, including the full decoded staircase and UV0-only replay. Log at D:/blab/p126/unreal/build/unreal-052/1282-clang.log.
- Native package compile and SceneBridge, Stage1207 and Reopen1207 remain for the Hub rerun. Earlier failing evidence at D:/blab/p126/uecheck/native.log:2017 and D:/blab/p126/uecheck/stage2.log:1841. Run the stage in a fresh disposable project and reopen the saved map in another process. Check the automation result lines independently of the process exit status.
- The review follow-up rejects oversized LOD groups and invalid mesh levels before they affect the preview. Rebuild checks actual render LOD count before updating screen thresholds. SceneBridge exercises invalid groups and indices followed by a valid replacement using the accepted threshold.
- Independent test1282 MSVC rerun passed 120/120 (build/unreal-052/test-role-1282-rerun/msvc.log). Review1282 approved the corrected candidate for Hub native retest.
