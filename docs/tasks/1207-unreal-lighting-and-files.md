# 1207: Unreal lighting and files

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 052 belongs to unreal.
- **Requirements:** R-04, R-06, R-11, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** unreal worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Use native captures and lighting where required. Verify Content folders, references and saved maps after rebuilding and reopening.

## Scope

Plan 052 covers unreal lighting and files. Coordinate with 051 Unreal scene bridge, 041 Lighting policies. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`bridges/unreal`, `tests/artist126/unreal`, `stress/artist126/unreal`, `tools/artist126/unreal_checks`. Use only the relevant subset.

## Acceptance criteria

1. Use native captures and lighting where required. Verify Content folders, references and saved maps after rebuilding and reopening.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1207-unreal-lighting-and-files.md with the relevant guide changes under ADR 0123.

## Outcome

Record the revision, checks, reviewer and outstanding limitations before handoff.

## Unreal verification

Exercise LinkLighting.cpp and LinkBake.cpp in Private/Tests. Check native capture placement and rebuild, unsupported lighting fallback, generated package references and preservation of local assets. Verify saved map after fresh reopen in Hub window.

Check LinkStaticAssets.cpp saved material references and package reuse after local edits. Use ll125_lights v1 reflection placement per 041 and probes.md, protect local overrides, mark native recapture needed. Keep unsupported routes unavailable. Include a repeatable validation path for the Hub to check saved map references in a fresh process, with no automatic writes to user maps.
Resolve named LOD polygon groups to source slots in LinkStaticAssets.cpp, including a lower LOD using only the second base material. Check saved and reopened MaterialIndex.

## Hub verification in disposable Unreal projects

1. Enable the tested plugin in a clean editor project. Run `Blendity.LiveLink.Lighting.Conversion` and the existing
   `Blendity.LiveLink.StaticAsset`. The conversion test covers capture bounds and eye offset, replacement, stale
   retirement, unsupported irradiance and preservation of a receiver-local capture through reconnect.
2. Create an empty `Probe1207.scratch` in the disposable project root. Start Unreal with
   `-BlendityDisposableMaps -BlendityStage1207 -ExecCmds="Automation RunTests Blendity.LiveLink.Stage1207"`.
   The fixture creates `/Game/BlendityStage/Room1207` and its mesh under `/Game/BlendityStage/Meshes` only when the
   fixture paths are unused. It saves two material references, verifies a one-section lower LOD still uses slot 1,
   checks identical reuse and refusal of a conflict, and restores the fixture after exercising saved material,
   body collision and per-section collision edits.
3. Exit fully. Launch a separate editor process on `/Game/BlendityStage/Room1207` with
   `-BlendityDisposableMaps -BlendityVerifySavedMap1207 -ExecCmds="Automation RunTests Blendity.LiveLink.Reopen1207"`.
   Verify the saved actor resolves the mesh, both material paths and both LOD mappings. Retain the log. The reopen
   test reads the already-loaded map and revalidates the saved native source fingerprint without saving it.
4. With a rendering editor, send the v1 reflection fixture and move its center and capture eye independently.
   Observe the updated reflection, and run **Recapture linked reflections** after changing nearby geometry. Verify
   a local override and an unrelated authored capture survive retirement, reconnect and recapture. Record static
   Reflection Environment and Lumen output separately. Preview placement and a queued update are distinct from a
   completed capture or saved native build data.
5. In the disposable nonpartitioned map, run `Blendity.Bake.Check /Game/BlendityStage/Room1207`. With CPU
   Lightmass configured, run the existing Build and Cancel commands. Verify cancellation preserves the last saved
   state, then run to completion, explicitly save the native build data and reopen. Repeat Check with Lumen GI,
   unavailable static lighting, and a transient or unsaved material reference. Confirm the unchanged local data and
   reported fallback. BAP1 inspection remains the separate atlas-preview path.

## Implementation evidence

The standalone Clang C++17 reflection helper passed 10 assertions for axis and unit conversion, independent eye,
zero offset, and transition clamping. The existing 1103 Clang inspector and both independent optimization modes
passed, including zero invalid acceptances. Unreal plugin compilation, rendering captures, fresh process map reopen,
Lightmass jobs, and the joined matrix await Hub verification. Applicable checks use the existing v1 lighting
capabilities. Negotiated revision126, source irradiance, and imported Unreal bake application are unavailable.
A pre-1207 static mesh package without the native source fingerprint remains usable in maps. Copying to its
occupied revision is refused because its clean native state cannot be established. Publishing a new copy uses a
new revision.

Native recapture calls the
[Epic reflection capture queue API](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Engine/UReflectionCaptureComponent).
Editor build and LOD mapping use Unreal's
[static mesh and section map API](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Engine/UStaticMesh).

Independent test052 ran the combined scene and reflection suite under Clang and MSVC, each passing 74/74.
Review052 approved after native state and section collision checks were added. The native checks still require the Hub editor window.
