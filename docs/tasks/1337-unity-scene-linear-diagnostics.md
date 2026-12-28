# 1337: Unity scene-linear diagnostics

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 #555 Hub brief 1337
- **Requirements:** R-05, R-10, R-11, Q-03. Editor diagnostic only. No shared project edits or runtime work.
- **Decisions:** ADR 0216, 1068 and 1132
- **Implementation:** Unity receiver worker
- **PR:** Hub integration

## Goal
Give the Mansion URP probe native pre-display HDR pixels and camera-bound observations alongside its existing display evidence.

## Scope
Opt-in editor API only. Restrict to a verifiable mono Linear URP route with post processing disabled. No PNG inversion, new effects, peer or acceptance changes.

## Likely files
RenderProfiles.cs and tools/ll125/tests/1337/.

## Acceptance criteria
1. Preserve the ordinary PNG API and metadata. Use a separate floating-point linear target. Keep HDR, signed finite RGB and top-left order in little-endian float32. Bind both observations and image hashes.
2. Observe each render independently including actual camera, frame, pipeline and control state. Reject unsupported or ambiguous data. Never infer playback, seed, exposure, filter order or locks.
3. Reject invalid data and existing paths, restore temporary resources and hooks after failures. Exercise defects and recovery offline.

## Tests and checks to run
Focused CPU tests, offline API diagnostics on both installed versions and fragment check. Hub owns native captures, broad builds and joined gates.

## Risks and edge cases
Separate renders can differ. End callbacks cannot certify shader internals or common playback. No parity claim.

## Documentation to update
changelog.d/1337-unity-scene-linear-diagnostics.md.

## Outcome
RenderProfiles.CaptureLinear observes UniversalCameraData inside the URP capture action. The display and linear requests run separately. The bypassed volume values describe stack state only. Unknown playback, applied exposure, sampling history, seed, denoise, scene revision, ordered filters and display transform prevent a 1068 lock.

Independent Test-Capture.ps1 caught a logged readback error that escaped the submit hook. Review identified URP debug views that could replace the final output. Reject active DebugHandler settings. Extending the hook through readback and encoding passed the CPU mock including 20 refusals and recovery. tools/ll125/tests/1096/check.ps1 passed package compilation, PNG conflict and retry on Unity 2022.3.22f1 and 6000.6.7f1 references. No native execution. Hub must check URP 17.6.0 reflection and calibrate signed float range, orientation, transfer and camera controls on the joined revision before using the data.
