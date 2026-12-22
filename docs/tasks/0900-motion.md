# 0900: playback and scrubbing

- **Status:** in review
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
Candidate based on `840457be`. In `src/scene/retarget.cpp`, `humanoid::rest_map` copies the skeleton and clones bone components. Previously `src/scene/sequence.cpp::overlay` called it for every active layer. With 16 distinct armatures and 12 active overlays each, the call sites imply 192 constructions per sample before and 16 after. This is a source count. The map lives only inside `sample_sequence`. For a single covering bar, `sample_pair` now samples directly into the destination. Crossfades still sample both inputs separately.

Run the animation group with `BLENDITY_TEST_FILTER=0900` in a scratch project and trash. The fixture compares each rig's channels against isolated sampling at frame 9, a reverse scrub to 2.5, mute and solo at 3 and reordered tracks at 4, then bakes twelve frames. Run 0879 for wrist, foot, hip, source, Undo and export checks and the full animation and editor groups for integration. Compare the same fixture on both revisions, profiling CPU sampling separately from GPU skinning. Keep the existing 32-strip sequencer stress budget of 2 ms on its own fixture (docs/PERFORMANCE.md).

Static diff check only. Hub checks pending for 0881 integration, independent review, Windows both configurations, Linux, audio sync, stress, CPU profiling and GPU skinning. No timing claim.

Hub follow-up. Independent review passed. Full Windows passed 5354 animation assertions. Joined stress and paired measurements remain open.
