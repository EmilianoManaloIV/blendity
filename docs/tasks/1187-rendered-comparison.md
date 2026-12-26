# 1187: Rendered comparison

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 032 belongs to material.
- **Requirements:** R-04, R-05, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** material worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Compare the live room, baked room and modeled mesh before and after a slot swap, save and restart. Check textured triangles, source pixels and visible output.

## Scope

Plan 032 covers rendered comparison. Coordinate with 023 Final updates, 026 Blockout surfaces, 027 Material translation, 029 Selective baking, 030 Late maps, 031 Local ownership. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/material`, `tests/artist126/material`, `stress/artist126/material`, `tools/artist126/material_checks`. Use only the relevant subset.

## Acceptance criteria

1. Compare the live room, baked room and modeled mesh before and after a slot swap, save and restart. Check textured triangles, source pixels and visible output.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1187-rendered-comparison.md with the relevant guide changes under ADR 0123.

## Outcome

Focused Windows C++17 group passed 232 checks with independent tests. Joined editor builds and native transfer evidence remain with Hub. See the material handoff for final revision and review.

## Focused verification

Use src/editor/artist126/material/a126_material_comparison.h and tests/artist126/material/a126_material_comparison.cpp. Compare face assignments, corner UV, sampled source and frame pixels against matched reference and flat control. Reject missing captures and wrong slot after restart. Run the focused C++17 group. Hub owns shared registration and joined editor checks.
Use tools/artist126/material_checks/a126_material_capture.cpp for paired whitespace-separated capture rows on standard input. The global group entry is tests/artist126/material/a126_material_group.cpp. Require independent live, baked and modeled samples before the swap, after the swap, on save and after restart.

Independent test engineers extended the focused suite. The combined Windows Clang C++17 group passed 232 checks with default flags and with -O1 -ffast-math. The Hub integration request includes the shared-file patch. Joined platform and native receiver checks remain open. See the material handoff for reviewed revisions, changes requested and evidence.
