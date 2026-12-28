# 1189: Folder layout

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 034 belongs to assets.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** ADR 0230 and ADR 0178.
- **Implementation:** assets worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Place assets by type, keep stable engine identifiers and resolve name clashes. Dry-run migration twice without duplicate assets or broken links.

## Scope

Plan 034 covers folder layout. Coordinate with 033 Asset catalog. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/assets`, `tests/artist126/assets`, `stress/artist126/assets`, `tools/artist126/assets_checks`. Use only the relevant subset.

## Acceptance criteria

1. Place assets by type, keep stable engine identifiers and resolve name clashes. Dry-run migration twice without duplicate assets or broken links.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

a126_assets_layout.h/.cpp. Follow design.md folders. Preview deterministic collision-free moves including existing unmanaged names, then apply via guarded native adapter retaining engine IDs and metadata. Recheck stale previews. Test case conflicts, cancellation, repeat preview/apply, interrupted moves and scripts kept inert. Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1189-folder-layout.md with the relevant guide changes under ADR 0123.

## Outcome

Implemented the layout planner and guarded apply in `a126_assets_layout.h/.cpp`. Test fixture `test_asset_layout()` covers type folders, script exclusion, occupied names, native identity, shared references, stale previews and retry after cancellation or interruption. Focused Windows Clang C++17 syntax verification passed. Native receiver checks and joined platform runs are pending.

The Windows Clang C++17 focused harness passed 338 checks across rounds 1188, 1189, 1193 and 1194 before independent test additions. Run "pwsh -NoProfile -File tools/artist126/assets_checks/check.ps1" from the worktree root. See the assets handoff for final candidate evidence and independent review. No geometry or timed stress workload applies.
