# 1185: Late maps

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 030 belongs to material.
- **Requirements:** R-04, R-05, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** material worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Handle missing, renamed and identically named files in different folders. Reject outdated results and retry failed downloads without blanking a working slot.

## Scope

Plan 030 covers late maps. Coordinate with 005 Revision rules, 024 Texture previews, 025 Slot identity. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/material`, `tests/artist126/material`, `stress/artist126/material`, `tools/artist126/material_checks`. Use only the relevant subset.

## Acceptance criteria

1. Handle missing, renamed and identically named files in different folders. Reject outdated results and retry failed downloads without blanking a working slot.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1185-late-maps.md with the relevant guide changes under ADR 0123.

## Outcome

Focused Windows C++17 group passed 232 checks with independent tests. Joined editor builds and native transfer evidence remain with Hub. See the material handoff for final revision and review.

## Focused verification

Use src/editor/artist126/material/a126_material_maps.h and tests/artist126/material/a126_material_maps.cpp. Track map request by binding and full resource identity, revision and quality. Verify same basename, rename, retry, stale preview, Undo. Run the focused C++17 group. Hub owns shared registration and joined editor checks.
Use a126_material_transfer.h to bind the effect policy, selective CPU bake and map delivery on the sender. Verify delayed results cannot commit after a change in source, peer or preference. The procedural UV route requires a real frozen Material. Geometry-dependent projections require a separate chart point callback.

Independent test engineers extended the focused suite. The combined Windows Clang C++17 group passed 232 checks with default flags and with -O1 -ffast-math. The Hub integration request includes the shared-file patch. Joined platform and native receiver checks remain open. See the material handoff for reviewed revisions, changes requested and evidence.
