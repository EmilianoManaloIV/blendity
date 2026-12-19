# 0831: Save Unity Live Link meshes in Assets

- **Status:** in review
- **Authorization:** Owner requested downloaded Live Link meshes in the Assets folder.
- **Requirements:** R-06
- **Decisions:** ADR 0055, ADR 0086, ADR 0178
- **Implementation:** implementer, independent test engineer and reviewer, with Hub integration.
- **PR:** [Live Link mesh assets](https://github.com/EmilianoManaloIV/blendity/pulls?q=is%3Apr+head%3Atask%2F0831-live-link-mesh-assets)

## Goal
Find received geometry in Unity's Project window and keep it when saving and reopening the scene.

## Scope
- Persist the Unity bridge's received static, skinned, blend shape and LOD meshes under Assets/Blendity Live Link/Meshes as native .asset files.
- Preserve the existing wire protocol and other bridges. No raw GLB archive, project-wide saves, automatic file deletion or changes to unrelated user assets.

## Likely files
- Implementer owns bridges/unity/com.blendity.livelink/Editor/LiveLinkApplier.cs, LiveLinkWorld.cs, LiveLinkClient.cs and related bridge helper or metadata files.
- Test engineer owns bridges/unity/com.blendity.livelink/Tests/Editor/ReplayTests.cs.
- Hub owns docs, versioning, packaging, real Unity verification and publication.

## Acceptance criteria
1. Each linked mesh and LOD has a persistent Unity asset. Repeated mesh messages and reconnects on the saved object update the same asset and GUID, including renderer transitions.
2. Keep vertex updates live. Save settled changes and flush on disconnect without writing files for every frame. Retain skinning, morphs, submeshes and collider references.
3. Reopening the scene retains usable geometry. Remote names cannot redirect writes, duplicate names stay distinct and a manually substituted mesh must not be mutated or destroyed. Removing an object or LOD keeps its asset.
4. Exercise saved assets on a recorded session, replay and scene reload in disposable Unity projects.

## Tests and checks to run
- Unity EditMode replay with Unity 2022.3 and Unity 6. Inspect logs and XML and check the native fixture path.
- Run Unity metadata and bridge packaging checks, changelog check, independent review and CI. No native engine or geometry kernel changes.

## Risks and edge cases
Generated files must not overwrite imported or hand-authored assets. Keep saves scoped and avoid per-frame imports. Use scratch projects only.

## Documentation to update
Unity bridge README, docs/LIVELINK.md, ADR 0178 and changelog.d/0831-live-link-mesh-assets.md with shared documentation sections.

## Outcome
Bridge 1.1.1 writes Unity Mesh assets by linked object and LOD. The editor and both replay runners
use scoped asset paths. The runners require all three replay cases to pass in disposable projects.

- Runtime, Editor and test assemblies compiled against 2022.3.22f1 and 6000.6.7f1 on Windows
  with Roslyn, the installed Unity references and cached Test Framework 1.1.33. Built-in pipeline only.
- Mono decoded the recorded stream (70 messages, 8 main and 2 LOD meshes, no leftover bytes).
  Both Unity archives reproduced exactly and matched source (50 and 52 entries respectively).
  Seven runner result checks, metadata, coverage map and changelog checks passed.
- Independent source review approved after fixing private clip reuse and XML verification.
  Unity reported no active Editor license on both versions before running any EditMode tests.
  In-editor saves, reconnect, scene reload and VRChat SDK interaction remain unverified.
- The owner requested refreshed downloads. Build the bundled bridge on all three platforms from this
  revision using the existing stable artifact workflow. Keep the application version and tag unchanged.
