# 1181: Blockout surfaces

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 026 belongs to material.
- **Requirements:** R-04, R-05, Q-03 through Q-06
- **Decisions:** ADR 0129 for generated Blockout mesh and landing semantics. ADR 0123 for changelog and architecture notes.
- **Implementation:** material worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Verify parent, room, piece and face overrides, texture scale, offset and seams on generated geometry. Match the same room after bake and unbake.

## Scope

Plan 026 covers blockout surfaces. Coordinate with 019 UV channels, 025 Slot identity. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/material`, `tests/artist126/material`, `stress/artist126/material`, `tools/artist126/material_checks`. Use only the relevant subset.

## Acceptance criteria

1. Verify parent, room, piece and face overrides, texture scale, offset and seams on generated geometry. Match the same room after bake and unbake.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1181-blockout-surfaces.md with the relevant guide changes under ADR 0123.

## Outcome

The focused Clang C++17 surface guard passed 13 checks. The native locator, authored material assignments, absolute corner UVs and Bake/Unbake fixture passed Windows Clang syntax verification. Joined runtime and receiver matrix evidence are pending Hub registration and build. See the material handoff for independent review.

## Focused verification

Use src/editor/artist126/material/a126_material_surfaces.h and tests/artist126/material/a126_material_surfaces.cpp. Resolve inherited overrides and transform per-corner UV with seam discontinuity. Compare live/baked/unbaked and reject nonfinite UV. Run the focused C++17 group. Hub owns shared registration and joined editor checks.
Share a126_material_finite.h with 1182 and 1187 to check serialized floating-point values under aggressive compiler optimization.

Independent test engineers extended the focused suite. The combined Windows Clang C++17 group passed 232 checks with default flags and with -O1 -ffast-math. The Hub integration request includes the shared-file patch. Joined platform and native receiver checks remain open. See the material handoff for reviewed revisions, changes requested and evidence.
