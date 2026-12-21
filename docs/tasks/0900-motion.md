# 0900: playback and scrubbing

- **Status:** approved
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** R-01, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Animation owner with independent verification
- **PR:** pending Hub integration

## Goal
Profile sequence.cpp and animation.cpp with 16 rigs and 12 layered tracks each. Test scrub, playback, mute, solo, reorder and bake. Measure CPU posing and GPU skinning separately.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0881. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `src/scene/sequence.cpp`
- `src/scene/animation.cpp`
- `src/editor/seq_audio.cpp`

## Acceptance criteria
1. Retain the existing sequence test budget on its own fixture. Compare poses, foot placement, hips, track ordering, source clips, Undo and reopened exports. Confirm audio and timeline sync.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0900 cases, then animation and editor checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0900-motion.md` and this task outcome.

## Outcome
Pending implementation and independent verification.
