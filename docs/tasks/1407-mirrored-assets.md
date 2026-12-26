# 1407: Preserve mirrored UV splits in reusable Live Link geometry

- **Status:** in review
- **Authorization:** Hub assignment for the combined 1.2.6 draft at c362a62fc
- **Requirements:** R-05, R-06, R-11, Q-03, Q-06
- **Decisions:** ADR 0183 and 0213
- **Implementation:** mirror1407
- **PR:** [#556](https://github.com/EmilianoManaloIV/blendity/pull/556)

## Goal
Keep static asset delivery compatible with an already installed mesh when adjacent source triangles
share UV coordinates but have opposite tangent signs. The mesh worker splits the shared vertices
and the reusable geometry currently does not, so Unity can refuse an unchanged mesh.

## Scope
Use the same real MikkTSpace callback for both GLB callers. Keep strict receiver checks, UV seams,
ordered baked corners, winding, material grouping, non-link fallback and existing transfer limits.
No receiver, protocol or general file export changes.

## Likely files
- src/editor/ll125/ll125_asset_adapter.cpp
- tests/ll125/test_1073.cpp

## Acceptance criteria
1. Exercise the real mesh worker and asset adapter on one flat square with UVs (0,0), (1,0),
   (1,1), (1,0). The two GLBs have six split vertices, opposite tangent signs, identical raw
   indices, source IDs, normals, positions and primary UVs. Ordered GLB IDs are 0,2,1,0,3,2.
2. Supplemental delivery keeps the same frame and ordered chart values where no additional
   chart seam is needed. Ordinary UVs on the square keep four vertices.
3. The 28 KiB payload and mesh eligibility limits remain enforced. File export stays unchanged.

## Tests and checks to run
Focused native CPU regression under 1407 plus 1073, 1322, 1174 and 1178. Hub owns joined builds,
full groups, editor, stress and live Unity delivery in both arrival orders.

## Risks and edge cases
Tangent data increases payload size. Oversized assets must fall back without dropping a channel.
Missing UVs should still use existing fallback. Tangent discontinuities must never be welded.

## Documentation to update
Changelog fragment with README and usability edits.

## Outcome
Asset capture now supplies the worker tangent callback before the existing size check.
Independent tests in ll125_1073 exercise the actual worker and asset adapter using a mirrored and
continuous square, synthetic chart, oversized payload and nine-slot refusal. Run with
BLENDITY_TEST_FILTER=1407 and --group ll125_1073.
All 15 Python controls passed. The CPU model reproduced the old mismatch and matched the
patched split layouts. Native execution, joined builds, stress and live delivery remain with the Hub.
