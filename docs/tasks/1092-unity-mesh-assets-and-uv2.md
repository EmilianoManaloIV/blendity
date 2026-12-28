# 1092: Unity mesh assets and uv2

- **Status:** in review
- **Authorization:** owner 1.2.5 plan, Hub 1092 on 439a18a3
- **Requirements:** R-05, R-06, R-11 geometry and lighting, Q-03 through Q-06. R-10 unaffected.
- **Decisions:** ADR 0178, 0183
- **Implementation:** assigned Unity worker
- **PR:** Hub integration

## Goal
Keep chart corners attached to their source triangles through Unity mesh updates and reloads.

## Scope
Validate the incoming mesh before native asset writes. Keep the existing renderer and LOD ownership model, prefab references, instance collision, local overrides and sender protocol. No changes to camera filters, edit history or Unity dispatch.

## Likely files
- bridges/unity/com.blendity.livelink/Editor/GlbReader.cs
- tools/ll125/tests/1092/

## Acceptance criteria
1. Mirror X, restore winding and flip V once. Preserve separate chart corners across material slots, skin and morph channels and deformation.
2. Reject incomplete or invalid channels before updating any native mesh. Legacy meshes without charts still load.
3. In a disposable Unity project verify two instances, a prefab, LOD and skin survive save, reload and player build with independent collision and stable owned asset references.

## Tests and checks to run
Run a standalone reader fixture including malformed data and replay. Hub schedules Unity sandbox, profiler, player, platform suites and stress. Compare against 1064 identities, 1073 reuse, 1075 charts and 1091 dispatch.

## Risks and edge cases
Mixed primitive layouts can silently discard a chart. Avoid welding by source vertex, new per-frame work or mutating existing objects on decode failure.

## Documentation to update
changelog.d/1092-unity-mesh-assets-and-uv2.md

## Outcome
On base 439a18a3, pwsh -File tools/ll125/tests/1092/check.ps1 passed including chart seams, normalized strides, malformed inputs and replay. Independent CPU testing found invalid source maps, null charts, skin data and non-finite deformation accepted. All 12 independent cases passed after correction on GlbReader blob 8effb50f. Review identified missing skin channels, joint count mismatches, invalid weight sums and malformed slots. Added rejection cases and reran the standalone fixture successfully on reader blob 0902d193. See Sandbox1092.cs for the isolated Unity Built-in Windows check. Native asset, prefab, LOD, skin, collision, material persistence, player and mixed-peer checks await Hub slots. The sandbox supplies two native materials locally. Transport deduplication is separate from per-renderer ownership.
