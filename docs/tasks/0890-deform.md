# 0890: deformation

- **Status:** in review
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** R-02, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Modifiers owner with independent verification
- **PR:** pending Hub integration

## Goal
Profile weight creation in mesh_deform.cpp and invalidation in modifiers.cpp. Separate first application from warm updates. Review modifier stack changes independently of the weight calculation.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0881. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `src/scene/mesh_deform.cpp`
- `src/scene/modifiers.cpp`

## Acceptance criteria
1. Target ≤200 ms cold at eight threads and ≤5 ms warm. Compare all 20,002 vertices on the 1,280-triangle cage, nonuniform edits, fresh rebind and invalid inputs. Prior timing attempts establish no speedup.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0890 cases, then modeling and editor checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0890-deform.md` and this task outcome.

## Outcome
Candidate on `4d3079ba`. Each range of stale rows now shares three private
scratch arrays. Each ordinary contributing triangle uses seven explicit sine
calls instead of fifteen before compiler optimization. The vertex and face
special cases and accumulation order are unchanged.

Reviewed invalidation separately. `MeshDeformModifier::modifier_dependency_hash`
in mesh_deform.cpp tracks the relative transform, cage mesh and both versions.
The stack consumes the dependency in scene.cpp. The weight cache also checks
the binding, dimensions and each input position. No stack or warm product changes.

Filter modeling by `0890 mesh deform` for the stress-sized sphere, stretch,
nonlinear cage edit, invalid row recovery and comparison with a fresh binding.
Run the other `mesh deform` cases for rejected cages, undo and reload.
Independent review and 16 checks on each Windows configuration passed. Linux, stress and 0881 paired measurements are
pending. Compare all positions against the baseline separately. No speedup
or compliance with the cold or warm budgets is established.
