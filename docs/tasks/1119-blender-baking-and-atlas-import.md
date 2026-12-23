# 1119: Blender baking and atlas import

- **Status:** in review
- **Authorization:** owner-approved Blendity 1.2.5 plan, Hub task 1119
- **Requirements:** R-05, R-06, R-10, R-11, Q-03 through Q-06
- **Decisions:** ADR 0055, 0183 and producer atlas contract 1065
- **Implementation:** Blender receiver modules
- **PR:** Hub integration

## Goal
Inspect transferred HDR lighting on static UV2 geometry and explicitly bake diffuse lighting into a separate Cycles image.

## Scope
- Validate negotiated pages and trusted binding on CPU. Use a separate emission preview and scratch bake copies. Keep legacy traffic, authored slots and native overrides untouched.
- Dispatcher, UV2 delivery, package and render comparisons belong to joined tasks.

## Likely files
- bridges/blender/blendity_livelink/{lightmaps,native_bake}.py
- tools/ll125/tests/1119/

## Acceptance criteria
1. Probe 1065 red and green texels with lower-left UV2 and ST. Reject stale or unsupported data before publication.
2. Preview uses only emission and packed float data. Reopen without external files.
3. Success and cancellation leave source selection, slots, nodes and UV state unchanged. Discard partial images.

## Tests and checks to run
Run CPU fixtures and request independent test then review. Hub schedules Blender bake, cancel, save/reopen, render and responsiveness checks. No per-frame bake or source edits. Caller controls undo for attaching results.

## Risks and edge cases
Reject absent UV2, advanced channels and stale identity. Keep scratch data alive until Cycles stops.

## Documentation to update
changelog.d/1119-blender-baking-and-atlas-import.md

## Outcome
Eight CPU tests passed on the candidate based on 439a18a3. Independent tests cover decoding. Review prompted a render collection visibility fix and stronger graph checks. Hub owns joined sender binding, actual Blender bake and cancellation, reopen, package and renderer comparisons. The bridge exposes explicit Python helpers pending trusted transport and caller integration.
