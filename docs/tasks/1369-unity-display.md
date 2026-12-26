# 1369: Measure Unity display controls on one frozen frame

- **Status:** in review
- **Authorization:** Hub assignment for owner-approved 1.2.5 #555, visual-next470b section 3
- **Requirements:** R-05, R-10, R-11, Q-03, Q-05
- **Decisions:** ADR 0216, 0123, 0134
- **Implementation:** planning task for cross-cutting Unity controls with 1365/1367/1370
- **PR:** [Hub #555](https://github.com/EmilianoManaloIV/blendity/pull/555) pending integration

## Goal
Tie display bytes and observed EV0 Standard output to one measured native pre-display frame. Bypassed volume settings cannot establish applied gain.

## Scope
- In: opt-in editor diagnostics for frozen mono Mansion 0 then 66 under the 1365 contract. Preflight the same URP camera with separate controls.
- Out: ordinary captures, wire, receiver clock and freeze (1367), proof validator (1370), parity or release credit.

## Likely files
- bridges/unity/com.blendity.livelink/Editor/RenderProfiles.cs and companion display math with meta if needed
- tests/ll125/display1369 focused CPU test

## Acceptance criteria
1. Require successful same-camera native float calibration before capture. Check dark, neutral, colored and HDR levels against known inputs and independent expected bytes. Exercise and reject deliberate gain mismatch. Restore camera and render state on failures.
2. One observed mono Linear URP HDR 1920x1080 float request per scene shot. Fail closed on unknown route, post, AA, jitter, dynamic resolution, scale, multisampling or nonfinite values. Require one applied renderer instance across all clears and the shot, plus a finite projection matching the camera and URP non-jittered matrices. Keep legacy behavior.
3. Preserve original top-left RGB32F_LE, derive display with explicit gain one, clamp, sRGB and nearest byte. Verify encoded output. Bind capture ID, hashes, calibration and ordered effective controls in separate versioned native receipt. No overwrite or claimed lock.

## Tests and checks to run
- Unit: focused CPU tests for transfer boundaries, order, invalid controls, mismatched gain and rejected state. Independent test then review.
- Stress: none for offline capture. Hub owns joined builds, editor, GPU, native preflight, 0/66 repeats and abort paths.

## Risks and edge cases
Unity may substitute targets, log errors silently or change URP internals. Reject uncertain observations. Calibration is specific to this diagnostic route.

## Documentation to update
- changelog.d/1369-unity-display.md

## Outcome
The independent test-engineer and a repeat run passed 8/8 checks with
`dotnet run --project tests/ll125/display1369/DisplayCpuChecks.csproj --configuration Release`.
The CPU suite exercises FrozenDisplay including all byte thresholds, mismatch rejection,
clipping and orientation, plus FrozenRoute checks for changed renderer identity, jitter and nonfinite matrices. Roslyn compiled the editor bridge against Unity 6000.6.7f1 and
the 1132 v20cd scratch runtime references with five unrelated obsolete API warnings.
RenderProfiles.CalibrateFrozen must run before each freeze. CaptureFrozen consumes that
preflight once. The schema 2 receipt records controls measured on uniform clears and a
CPU double-gain negative control. The CPU derives the scene PNG from the single linear readback.
Hub must check actual URP clears, restoration, camera and pipeline drift, readback,
PNG decode, no overwrites, synchronized shot receipts and repeatability. The first review found renderer substitution and camera-side jitter gaps. ObservePass now checks both through FrozenRoute. Hub retains the independent follow-up verdict in the round handoff.
