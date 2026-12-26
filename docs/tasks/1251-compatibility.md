# 1251: Compatibility

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 096 belongs to quality.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** ADR 0123 for the changelog, ADR 0182 for recovery, and ADR 0211 for Live Link negotiation.
- **Implementation:** quality worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Test older projects and mixed bridge versions, missing packages, offline work and non-ASCII paths. Verify migration and recovery on copies.

## Scope

Plan 096 covers compatibility. Coordinate with 004 Capability exchange, 006 Settings, 089 Test infrastructure. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`tools/artist126/quality`, `tests/artist126/quality`, `stress/artist126/quality`, `tools/artist126/quality_checks`. Use only the relevant subset.

## Acceptance criteria

1. Test older projects and mixed bridge versions, missing packages, offline work and non-ASCII paths. Verify migration and recovery on copies.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1251-compatibility.md with the relevant guide changes under ADR 0123.

## Implementation contract

Use tests/artist126/quality/a126_quality_compatibility.cpp and ../../test_common.h. Keep the scene round trip in a separate function in a126_quality_scene.cpp so the other tests can also link in isolation. Define test_a126_quality() in the scene file to call test_a126_quality_policy() from the compatibility file before testing the scene. A focused scratch driver can then call the policy function directly. Use test_dir() and unique scratch copies. No network, editor launch or live installation.

- Load a copy of tests/fixtures/sky_sun_bakes/gradient/Legacy.scene through product scene IO in a path with spaces and non-ASCII characters. Save the migrated copy, reopen and check known object identity and values. Simulate an interrupted write on a disposable copy, reject it, recover from the retained backup and verify original bytes.
- Exercise 006 Store on missing legacy data, defaults, offline local edits, saved bytes reopened in a fresh store and a bad migration preserving current state. Use real files on a Unicode path.
- Use real ll125::parse_offer and 004 preflight for lighting126 and volumes126 on all four app names. Include disconnected, legacy, mixed versions, missing and mismatched Light Volumes alongside supported base lighting, busy, reconnect with stale binding, then current success. Assert actionable denials. These checks cover negotiated features only. Real package and renderer verification requires Hub.
- Run focused C++17 tests against available producer revisions plus 089 selftest and changelog check. Hub runs joined test_a126_quality on Windows/Linux after integrating 004 and 006. No substitutes for live endpoints.

## Outcome

- The compatibility suite uses isolated Unicode project paths for settings and legacy scene copies. The scene test saves and reopens the tracked fixture, checks its original object and mesh, then restores the original bytes from a project recovery checkpoint after a truncated write.
- Windows Clang C++17 syntax check passed for `a126_quality_scene.cpp` with `-D_CRT_SECURE_NO_WARNINGS -Isrc -fsyntax-only`. Focused Windows Clang tests passed 96 checks across five cases against 004 commit 99dc5612a and 006 tree 069e294ee. A separate isolated project IO harness passed 11 checks, including backup and byte recovery. The independent tester added an edited height and a rejected empty save to the scene check. Scene serialization runtime, joined Windows and Linux suites, live receiver, package and renderer checks are pending. This round adds functional compatibility checks and has no timed stress measurement.
