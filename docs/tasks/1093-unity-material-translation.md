# 1093 Unity material translation

- **Status:** in review
- **Authorization:** owner 1.2.5 plan, Hub brief 1093 at 439a18a3
- **Requirements:** R-05 surface appearance, R-06 glTF factors, R-11 emission, Q-03 through Q-06. R-10 camera filters unchanged.
- **Decisions:** ADR 0215 (1067 draft), 0123, 0134
- **Implementation:** implementer
- **PR:** Hub integration

## Goal
Show equivalent material channels in Standard, URP Lit and HDRP Lit while preserving local assignments.

## Scope
Translate resolved surface data, reuse compatible generated materials and explain unsupported options. Receiver dispatch, persistence, texture decoding, undo and bake scheduling remain with their owners.

## Likely files
- bridges/unity/com.blendity.livelink/Editor/SurfaceProfiles.cs and companion
- tools/ll125/tests/1093/

## Acceptance criteria
1. Linear roughness ramp maps to inverse smoothness. Tangent green changes only for opposite handedness.
2. Pack metallic, occlusion and alpha, map emission, height and clipping, report toon approximation.
3. Reuse compatible instances, reject invalid data without mutation and retain a local shader on resync.

## Tests and checks to run
Exercise CPU fixtures and isolated Unity checks for all three pipelines. Hub verifies reconnect, reopen, frame budget, cancellation, full platform and stress suites on joined revision.

## Risks and edge cases
Avoid per-frame pixel work and cross-project caches. Keep previous output on failed translation. Never modify an existing material in place. Receiver records assignment undo.

## Documentation to update
changelog.d/1093-unity-material-translation.md

## Outcome
CPU fixture runs with `pwsh -NoProfile -File tools/ll125/tests/1093/check.ps1`. It records shader inputs using stand-ins. Joined compilation requires the 1091 partial receiver hooks. Real renderer, reload, packaging and performance checks remain with Hub.
