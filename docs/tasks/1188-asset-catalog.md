# 1188: Asset catalog

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 033 belongs to assets.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** ADR 0230 and ADR 0178.
- **Implementation:** assets worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Track each generated file, origin, revision and users across scenes. A shared texture must retain both references after a rename.

## Scope

Plan 033 covers asset catalog. Coordinate with 003 Identity. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/assets`, `tests/artist126/assets`, `stress/artist126/assets`, `tools/artist126/assets_checks`. Use only the relevant subset.

## Acceptance criteria

1. Track each generated file, origin, revision and users across scenes. A shared texture must retain both references after a rename.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

a126_assets_catalog.h/.cpp. Implement samples/assets.md plus Catalog(project,destination), put, find, entries, add, release, deterministic save/load with versioned bounded atomic validation. Reject duplicate identity, path aliases, stale updates and unsafe relative paths. Preserve users on metadata update. Persist original path and recoveredAt (UTC seconds, zero means active) for later rounds. Test rename across scenes, independent release, corrupt and wrong-project reload. Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1188-asset-catalog.md with the relevant guide changes under ADR 0123.

## Outcome

Candidate based on `727fe12adfed8370659e21271e9b94654251219c`. Catalog version 1 is a bounded, deterministic byte snapshot with an accidental-corruption checksum. The catalog checks project, destination and branch before publishing a fully validated in-memory snapshot. Native code owns durable atomic persistence and the check for real filesystem aliases. Paths use ASCII names with portable restrictions. Existing unmanaged content stays outside the catalog until a receiver can confirm ownership and a valid path.

The focused Clang C++17 syntax check passed for `a126_assets_catalog.cpp` and `a126_assets_catalog_test.cpp`. Fixtures cover rename, cross-scene release, duplicate native IDs, path aliases, stale revisions, restart and rejection of corrupt or wrong-scope snapshots. Joined Windows and Linux group execution and native bridge transactions remain pending.

The Windows Clang C++17 focused harness passed 338 checks across rounds 1188, 1189, 1193 and 1194 before independent test additions. Run "pwsh -NoProfile -File tools/artist126/assets_checks/check.ps1" from the worktree root. See the assets handoff for final candidate evidence and independent review. No geometry or timed stress workload applies.

Review follow-up limits snapshot loading to a fresh catalog. Successful insertion or loading ends initialization, including after an empty load or after the last asset is erased. Tests exercise same-scope stale snapshots, corruption on fresh instances, and successful initialization after a rejected load.
