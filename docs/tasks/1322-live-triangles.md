# 1322: Keep Live Link triangles aligned with baked corners

- **Status:** in review
- **Authorization:** Hub assignment for 1.2.5 release blocker on 727fe12ad
- **Requirements:** R-05, R-06, R-11, Q-01, Q-03
- **Decisions:** ADR 0183, 0213
- **Implementation:** geo1322
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)

## Goal
Keep linked static meshes compatible with their baked lighting across ordinary, asset and supplemental deliveries.

## Scope
Fix sender GLB geometry for unchanged source meshes. Preserve legacy delivery, strict matching,
material grouping, corner attributes and ordinary file export. Receiver ownership and retries belong to 1320 and 1321.

## Likely files
- src/scene/export.cpp
- tests/test_assets.cpp

## Acceptance criteria
- For the same linked static mesh, ordinary and asset GLBs match supplemental and bake source
  triangles in source face order within each slot, including diagonal and winding after GLB conversion.
- When UV2 adds no splits, raw primitive indices agree. Genuine seams retain distinct chart coordinates
  and source IDs. UV0 stays with its original corner.
- File export without Live Link attributes retains its existing triangulation.

## Tests and checks to run
Decode CPU GLBs for quads, triangles and concave polygons, including multiple slots and a chart seam.
Check private r2-r8 evidence read-only. Hub runs joined assets, livelink, editor and geometry stress
and repeats the live matrix on a verified candidate.

## Risks and edge cases
Mirroring before tessellation can change a diagonal. Avoid mutating a shared render cache on the mesh
worker. Retain existing fallback for explicit triangulation and invalid charts.

## Documentation to update
Changelog fragment and usability entry.

## Outcome
Both sender paths already request source IDs. The GLB writer now tessellates their original faces
and maps each corner through the winding reversal, retaining the existing supplemental chart path.
The three independent assets regressions passed 37 checks in a focused MSVC CPU harness linked
with the pinned release objects and rebuilt exporter. Offline replay of the shared fixture matched
all 120 and 108 ordered source triangles in each of seven captures and the available supplemental
index streams. The harness exercises the common GLB boundary. Joined builds, stress and live
delivery remain with the Hub.
