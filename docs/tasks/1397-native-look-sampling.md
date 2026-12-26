# 1397: Validate applied renderer sampling with native Look

- **Status:** approved by Hub for #555 on fcf790668
- **Requirements:** R-05, R-10, R-11
- **Decisions:** ADR 0216
- **Implementation:** 1132
- **PR:** #555 via Hub

## Goal
Compare renderer-specific settings on the native side without inventing a shared seed, physical lens or shader observation. Provide an offline proof path for both frozen Mansion shots.

## Scope and likely files
src/scene/ll125/ll125_look.*, the v1 compare import guard, tests/ll125/test_1068.cpp, tools/ll125/visual, tests, usage and changelog. Preserve existing LookCapture and v1 equality, 1389 diagnostics, raw transactions and archived evidence. No transport, producer, scene or sealed stage changes.

## Acceptance criteria
1. Add a native sampling policy for the directed Blendity Path to Unity URP pair. Explicit path seed 1 differs from inapplicable raster null. Reject unknown, missing, guessed, mixed-role and drifted settings. V1 import must reject contradictory sampler fields. No v1 relaxation or new Match verdict.
2. Derive both sides from validated transactions and applied records, including Path integration, raster pass, gain, camera and time evidence. Bind controls to the raw two-tick run and hashes. Reject stale or tampered controls. Provide a native CPU consumer and replay procedure with no build or executable launch in this round.
3. Even a verified sampler comparison cannot certify parity, clock consumption or review. Leave missing material, landmark, temporal shader and reviewer proof explicit. Reproduce prior diagnostics and reject negative controls.

## Checks and risks
Python CPU tests and read-only archived replay. Independent tests then review. Hub owns compilation, native tests, joined checks and future captures. No stress changes. Guard against bool/number coercion, incomplete histories and credit from self-reported settings.

## Outcome
- In review. Native compare_look_sampling compares canonical per-renderer records and returns only Invalid or ControlsOnly. No v1 Match for v2 evidence. Native and Python v1 readers reject conflicting sampler claims and duplicate controls.
- Offline replay checks the full frozen audit, original files, stage, card and supplied identities. Hash-bound native helper is optional. A Python-only report is blocked and explicitly native-unverified. No evidence is exported as a locked pair.
- 37 Python checks passed (5 independent 1397, 3 proof boundary, 4 sampler, 12 visual, 5 frozen, 8 pilot). Read-only 50df first, repeat and reconnect each reproduced the archived diagnostic and both settings records. Interrupted pilot and wrong Unity digest rejected. Static policy literal test and mocked transport checks grant no native credit.
- Reviewer found a relative helper lookup and ambiguous duplicate v1 keys. Fixed both, added regressions and received independent approval. All 222 fragments applicable.
- Native 1068 and 1083 tests and standalone helper await authorized Hub compilation and execution. Full settings, temporal shader consumption, independent scene observations and review still required.
