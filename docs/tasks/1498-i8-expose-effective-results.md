# 1498: Expose effective results

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task I8 for local implementation
- **Requirements:** R-04, R-11, Q-03
- **Decisions:** ADR 0223 for explicit overrides, no new persistence
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Expose effective results as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for I8 is the behavior below. Dependencies include I1, I2, I4, I5, I6, I7.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/editor/export_results.h, src/editor/export_results.cpp, tests/test_export_results.cpp and the matching fragment. U7 owns settings integration and the Hub owns registration, Learn and delivery wiring.

## Acceptance criteria
1. Show inherited, requested and actual resolution, format, compression and fallback reason. Distinguish transfer bytes from estimated runtime memory and test reset-to-inherited.
2. Preserve existing project data and unaffected behavior.

## Tests and checks to run
Use I1 Fields for inherited values and editable overrides. Compare the resolved request with actual encoded dimensions and codec settings from I4. Allow a confirmed page result or import readback and a reason supplied by the caller. Show unknown counts separately when missing. Exercise real UI reset, including repeated clicks and explicit zero. Verify unchanged siblings against I1 resolution. Run export_results and editor under Hub coordination. No geometry stress applies.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1498-i8-expose-effective-results.md

## Approved review repair
Findings 3 and 6 authorize project target selection in hub_templates and hub_newproject, switching in panels, per-peer Live Link results and atlas status, plus export_results regression tests. Keep encoded, queued and acknowledged states distinct. Verify target switches and stale results across peers.

## Outcome
Implemented export_results::texture, lightmap, describe and draw in src/editor/export_results.cpp using I4 TextureCopy and I5 LightmapCopy. Memory assumes one RGBA8 or RGBA32F base image per plane. Transfer counts exclude transport framing. The caller must provide current revision evidence and any destination fallback reason, persist resets, and drop stale results.

Four cases in tests/test_export_results.cpp cover the PNG copy, refusal, masked HDR atlas and Quest reset gestures. Static fragment check passed with 471 fragments. The Hub reserves builds and runs. Registration, U7 integration, current export evidence, Windows and Linux execution and independent review remain pending.