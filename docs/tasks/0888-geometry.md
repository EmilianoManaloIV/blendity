# 0888: drawing and Push/Pull

- **Status:** in review
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** Q-01, Q-02, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Geometry owner with independent verification
- **PR:** pending Hub integration

## Goal
Minimize the six Windows and three Linux curved problem cases. Classify the 394 overlap reports per platform by seed, contact and scale. Own draw_tool.cpp and affected geometry kernels.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0882. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `src/editor/draw_tool.cpp`
- `src/scene/mesh_tools4.cpp`
- `src/scene/mesh_tools.cpp`, `src/scene/mesh.cpp`, `src/scene/mesh_tools5.cpp`
- `stress/stress_main.cpp` and `tests/test_modeling.cpp`

The archived Windows 4489 report isolates sphere and hemisphere region 6
recesses in both directions, a torus band weld and a three-segment bevel
on subdivided cube region 2. Replay those exact inputs with nearby controls.
Record each Push/Pull overlap by deterministic selection, contact, requested
distance, mode and input scale without enabling the debug failure switch.

## Acceptance criteria
1. No new failing seeds, overlaps or lost UVs, material IDs or winding. Add an exact reproduction and negative control for each correction. Keep detector tolerances unchanged.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0888 cases, then modeling and editor checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0888-geometry.md` and this task outcome.

## Outcome
The Hub's Windows debug replay of the 4489 cases (`diagnose888/curved/run.log`)
showed a collapsed inner ring edge on the four Recess walls, seven quads
whose opposite corners welded together in one torus operation, and a corner
patch running back along its twin on the bevel. Inset now stops short of a
pinch. Selected welds discard newly collapsed quads, and the bevel checks
for retraced arcs at the full diagonal area limit. Detector thresholds,
Draw and the Push/Pull operator are unchanged.

The Windows debug replay (`diagnose888/pushpull/latest.md`, debug switch
promoting overlaps to problems) attributed 394 results to unwelded cube
(176), collinear corners and sliver (50), non-planar cube (40), inset cube,
star and inside-out cube (30 each), tunnel (15), 128-sided cylinder (11),
non-manifold fin (8), sheared box and thin wall (2 each). Run plain
`pushpull` to retain each case's seed, selection and sample index, face
IDs, scale, signed distance, through/contact relation, mode, outcome and
overlap increase. The existing size cutoff is reported separately.

The Windows baseline (`classify888b/pushpull/latest.md`) contains 394
individual rows, 192 merge and 202 new face. Of these, 322 had no limit
in the requested direction, 22 stopped short by request, 6 requested
exact contact and 44 went past the limit by request. There were 346
wall results and 48 moves. The input diagonals rounded to six places
were 1.414355 (2), 1.732051 (312), 1.955122 (40), 2.289104 (2),
2.429556 (8) and 2.672186 (30). Seed 1234587 is shared by the non-planar
and unwelded cubes. Compare the mesh name as well as seed, selection,
sample and mode when matching runs.

The initial 0.1% edge floor still left the open raised rim's wall overlapping
its border (baseline `diagnose888/curved/run.log`, f15 and f180). The inset
bisection now retains 2% of the original edge length. The Hub's joined
Windows probe passed 3,433 checks with that floor. All eight Recess inputs
added 16 faces and reported no overlaps. The regression test now
also requires one strip and one wall per original boundary edge, and all
three selected faces to remain selected.

`git diff --check` passed. Filter `0888 Push/Pull surfaces` for the six
Windows cases and smaller border, short weld and single-segment controls.
Rerun the strengthened assertions on both Windows configurations and Linux.
Joined stress comparison and final independent review remain with the Hub.

Hub follow-up. Independent review passed. 3441 joined Windows checks passed. The full curved workload dropped from six problems to zero across 5032 operations and from 67 to 66 overlap cases. The same 394 Push/Pull overlaps remain. Joined stress and paired measurements remain open.
