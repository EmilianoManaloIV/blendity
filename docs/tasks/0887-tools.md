# 0887: first operation

- **Status:** in review
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** R-08, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Modeling owner with independent verification
- **PR:** pending Hub integration

## Goal
Trace Grid, Array and Spin / Lathe from invocation through first preview and final geometry. Separate setup from sustained dragging. Profile before reusing buffers or scheduling work.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0881. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `src/editor/scene_view.cpp` (modal_begin), `src/scene/mesh_tools4.cpp` (Spin), `src/scene/mesh_tools5.cpp` (Grid and Array), `tests/test_modeling.cpp`
- `src/scene/mesh_tools3.cpp` and `src/scene/mesh_internal.h` (shared interpolation)

## Acceptance criteria
1. Bring the 104–118 ms first-use cases within the 100 ms limit, with 50 ms as the stretch goal. Preserve parameters, topology, cancellation, Undo and Redo.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0887 cases, then modeling and editor checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0887-tools.md` and this task outcome.

## Outcome
Candidate on 840457be. [Cold survey](../../stress/stress_survey.inc#L1298) selects all applicable elements on a Sphere and invokes `edittool` followed by a frame. The [historical baseline](../../stress/results/baseline.md#L901) records Spin at 97.9 ms, Grid at 95.8 ms and Array at 97.3 ms. These figures describe a different run from the approved brief.

- Grid and Array go through modal_begin, edit_op and run_last_op. The saved values already produce the initial mesh, so modal_begin skips its second evaluation. Changed drag or wheel input still reruns from LastOp.before. Enter keeps the preview and Escape restores the starting mesh.
- Grid formerly rebuilt all faces for every side split. Cuts on unmarked meshes without corner colour layers now enter neighbours in one pass. Marked edges, wires and corner colours still use split_edge. Array filters faces once per shape and refreshes normals after each imprint.
- Spin runs directly in edit_op. Ring rotations are computed once per step and connected endpoints are marked during strip construction, removing the edge scan per vertex. No worker or persistent cache was introduced.

The first joined Windows check failed exact Grid positions. A diagnostic isolated a 1.49012e-08 difference at vertex 81 with equal corner indices. In the compiled side loop MSVC used divss for Z at offset 0x207, while split_edge used mulss by the rounded reciprocal at 0xd2. Both paths now call one out-of-line interpolation function. The history test also separates creation and Spin with a frame and resolves the cube by ID after scene swaps. The exact geometry checks remain in place.

The repair passed a static diff check. Rerun `BLENDITY_TEST_FILTER=0887` in modeling, then modeling and editor groups and full `blendity_stress --only cold_first_use` without quick mode on both revisions. Check Push/Pull and editor stress separately. The survey checks Edit Mode, so require geometry and history tests before crediting any timing. Sustained drag, runtime equivalence, the 100 ms limit and independent verification remain pending.

Hub follow-up. Independent review passed. 1,273 joined Windows checks passed, including exact Grid positions and Spin history. [Paired measurements](../perf/0910-results.md#first-use-measurements) then placed Grid and Array under 100 ms. Spin missed the limit until [0917](0917-spin.md) distributed the dense overlap work on redraw. Sustained dragging remains a separate check.
