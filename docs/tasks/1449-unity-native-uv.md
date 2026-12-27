# 1449: Preserve Unity native lightmap charts on ordinary reconnect

- **Status:** in review (approved for dispatch by Hub)
- **Authorization:** 1.2.5 #555 urgent t2 and t3 lighting regression on 9bfddc507
- **Requirements:** R-07, Q-03, Q-05
- **Decisions:** ADR 0134, existing Unity lightmap ownership and override rules
- **Implementation:** Unity receiver correction
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)

## Goal
Keep the actual Unity-baked mesh and UV2 intact when the ordinary static GLB arrives before a refused lightmap supplement.

## Scope
Only the Unity ordinary static base mesh path and focused checks. No change to lighting preferences, page acceptance, shared asset ownership, sender, LOD or skin paths.

## Likely files
- bridges/unity/com.blendity.livelink/Editor/LiveLinkApplier.cs and LiveLinkWorld.cs
- bridges/unity/com.blendity.livelink/Tests/Editor/ReplayTests.cs
- tests/ll125/test_uv1449.py
- This spec and changelog.d/1449-unity-native-uv.md

## Acceptance criteria
1. Keep an assigned native chart on the exact linked owner and GUID, including cold receiver reconstruction. No raw UV2 copying between differently indexed meshes.
2. Compare actual submesh topology and exact positions, accepting a complete bijective renumbering at corresponding corners. Reject changed positions, connectivity, winding, splits and ambiguous mappings. Keep UV0 and deformation data in the actual mesh order.
3. Preserve validated explicit lighting replacements and existing mesh refresh, foreign asset and LOD rules. No stale chart on genuine replacement.
4. Bound comparison work to candidates with native lighting. Test duplicate positions, changed geometry and topology, owner and override paths.

## Tests and checks to run
Focused standalone C# checks, Unity EditMode regression source and independent test then review. Hub owns Unity runs. No builds or geometry stress.

## Risks and edge cases
Unwrapping reorders vertices. Position multisets and vertex counts do not establish identity. Explicit override must remain gated by accepted supplemental data.

## Documentation to update
Matching changelog fragment and 1131 handoff.

## Outcome
Standalone Roslyn compilation passed against Unity 2022.3.22f1 managed references both for the receiver and with EditMode sources. Independent test_uv1449.py compiled and ran the actual correspondence helper, covering a reordered seam, repeat delivery, vertex attributes, deformation mapping, changed positions, winding, split or collapsed vertices and invalid topology. The saved t3 wire frame 17 decoded with GlbReader and matched native position and index buffers (240 vertices, 360 indices). A displaced point failed. The independent reviewer approved the owner checks, cache mapping and supplement separation.

No Unity runs here. The t2 native indices were not saved. Its permutation and t3 cold persistence still need fresh native qualification, along with override, changed geometry, shared assets and LOD controls. Hub and 1131 own those runs.
