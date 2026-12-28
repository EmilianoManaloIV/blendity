# 1194: Retention

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 039 belongs to assets.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** ADR 0230 and ADR 0178.
- **Implementation:** assets worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Restore assets with references intact. Default to seven days per project, recheck ownership before expiry and test changes to time and retention.

## Scope

Plan 039 covers retention. Include a126_assets_service.h/.cpp to run maintenance after a complete sync and expose catalog status, migration preview/apply and restore in the Live Link command handler. Require a fresh native binding and invalidate previews when scope or epoch changes. The Hub owns editor and receiver wiring. Coordinate with 006 Settings, 038 Safe cleanup. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/assets`, `tests/artist126/assets`, `stress/artist126/assets`, `tools/artist126/assets_checks`. Use only the relevant subset.

## Acceptance criteria

1. Restore assets with references intact. Default to seven days per project, recheck ownership before expiry and test changes to time and retention.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

a126_assets_retention.h/.cpp. Restore via same guarded adapter without overwrite and expire only after fresh checks. Consume settings retention_days, default 7, UTC seconds. Test exact boundary, backwards time, changed policy, renewed use, changed fingerprint, conflicts, missing permissions and restart. Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1194-retention.md with the relevant guide changes under ADR 0123.

## Outcome

The retention module restores the original content path with renewed catalog references. Expiry uses the current per-project policy, skips files when proof of disuse or ownership is missing and defers when UTC precedes any recorded Recovery time. Each successful guarded transaction publishes the file change and staged catalog together. Focused coverage lives in `tests/artist126/assets/a126_assets_retention_test.cpp`. Joined builds, native transactions and endpoint verification remain pending Hub integration.

The Windows Clang C++17 focused harness passed 338 checks across rounds 1188, 1189, 1193 and 1194 before independent test additions. Run "pwsh -NoProfile -File tools/artist126/assets_checks/check.ps1" from the worktree root. See the assets handoff for final candidate evidence and independent review. No geometry or timed stress workload applies.

The independent review prompted a fresh-only load guard in 1188, support for UTF-8 unmanaged names in 1189 and a serialized receiver queue for maintenance and editor commands in 1194. The editor submission handle binds to one epoch. The receiver must invalidate it on authority changes and retain ownership of the catalog during each job. Console output emits a separate row for every proposed move. The shared editor patch belongs to Hub integration.
