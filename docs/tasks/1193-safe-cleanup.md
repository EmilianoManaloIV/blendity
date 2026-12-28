# 1193: Safe cleanup

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 038 belongs to assets.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** ADR 0230 and ADR 0178.
- **Implementation:** assets worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

After a complete matching sync, move only confirmed unused generated assets to Recovery. Skip uncertain ownership, local edits and externally referenced files.

## Scope

Plan 038 covers safe cleanup. Coordinate with 033 Asset catalog, 034 Folder layout, 035 Source deletion. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/assets`, `tests/artist126/assets`, `stress/artist126/assets`, `tools/artist126/assets_checks`. Use only the relevant subset.

## Acceptance criteria

1. After a complete matching sync, move only confirmed unused generated assets to Recovery. Skip uncertain ownership, local edits and externally referenced files.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

a126_assets_cleanup.h/.cpp. Complete current sync receipt must match project, destination, branch and current nonzero receiver epoch before automated retirement. Fresh native proof per asset, no unknowns, pending deletes, edits or outside users. Use guarded adapter to move into separate Recovery namespace with original path, timestamp and engine ID intact. Exercise failed moves, replay and two scenes. Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1193-safe-cleanup.md with the relevant guide changes under ADR 0123.

## Outcome

The cleanup module requests one guarded native transaction per eligible asset. A complete receipt authorizes a check, while fresh ownership, matching identity and bytes, and complete live and offline reference evidence determine eligibility. Each move uses the original relative path in the separate Recovery root. Failed and conflicting moves preserve the active catalog entry. Focused coverage lives in `tests/artist126/assets/a126_assets_cleanup_test.cpp`. Native adapter integration, joined builds, and endpoint verification are tracked by the Hub.

The Windows Clang C++17 focused harness passed 338 checks across rounds 1188, 1189, 1193 and 1194 before independent test additions. Run "pwsh -NoProfile -File tools/artist126/assets_checks/check.ps1" from the worktree root. See the assets handoff for final candidate evidence and independent review. No geometry or timed stress workload applies.
