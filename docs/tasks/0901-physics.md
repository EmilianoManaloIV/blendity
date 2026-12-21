# 0901: Play stability

- **Status:** approved
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** Q-01, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Physics owner with independent verification
- **PR:** pending Hub integration

## Goal
Profile Jolt bodies at 2,000 and 5,000 objects, compound collision and recovery. Check doorway, straight, L and U stairs, ascent, descent and 60-second impact recovery.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0881. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `src/scene/physics_jolt.cpp`
- `src/scene/colliders.cpp`

## Acceptance criteria
1. Preserve support, joint limits and negative controls. Distinguish a test capsule from built-in controller input. Record unsupported behavior separately. Reduced builds must report skipped Jolt cases.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0901 cases, then physics and editor checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0901-physics.md` and this task outcome.

## Outcome
Pending implementation and independent verification.
