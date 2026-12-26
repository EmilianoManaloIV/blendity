# 1183: Unsupported effects

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 028 belongs to material.
- **Requirements:** R-04, R-05, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** material worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Offer Auto Bake, Ask and Closest Native per material. Preserve source edits, show fallback limits and leave prior results intact on cancellation.

## Scope

Plan 028 covers unsupported effects. Coordinate with 004 Capability exchange, 006 Settings, 027 Material translation. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/material`, `tests/artist126/material`, `stress/artist126/material`, `tools/artist126/material_checks`. Use only the relevant subset.

## Acceptance criteria

1. Offer Auto Bake, Ask and Closest Native per material. Preserve source edits, show fallback limits and leave prior results intact on cancellation.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1183-unsupported-effects.md with the relevant guide changes under ADR 0123.

## Outcome

Record the revision, checks, reviewer and outstanding limitations before handoff.

## Focused verification

Use src/editor/artist126/material/a126_material_effects.h and tests/artist126/material/a126_material_effects.cpp. Compute per-material decision and visible limitation from capability, choice and confirmation. Cancel or missing capability must preserve prior output. Run the focused C++17 group. Hub owns shared registration and joined editor checks.

## Decision contract

Use the 004 session preflight and 006 per-material `unsupported` setting. The current caller
supplies a capability decision for its candidate route and the stable material ID, source
revision, and binding generation. Ask approves only that exact tuple. Closing or cancelling
a prompt leaves it unapproved. Denied, invalid and unapproved decisions keep prior output.

Classify the real source material. Procedural color and spatial projections can be flattened
for this transfer. Lighting layers, stylized response, refraction and volumes require a
labeled native approximation. Keep the source as-is and build the editable fallback from its
transferable values. Use the existing surface translation validator for the resulting descriptor.
Source mutation, bake execution, settings persistence and editor/transport wiring remain with
their assigned rounds. Apply ADR 0211 for missing or stale capabilities and ADR 0123 for the
documentation fragment.

Focused cases cover ordinary materials, all three signed-off settings, stale approvals
after source edits or reconnect, mismatched material identity, unavailable receiver
capability, invalid descriptors and separation of spatial and lighting effects.

### Evidence

The Windows focused Clang 21.1.6 C++17 runner passed 32 checks in three cases
from `tests/artist126/material/a126_material_effects.cpp`. The test-only runner
defines `g_fail` and `g_checks`, then calls `test_a126_material_effects()`.
It builds with `clang++ -std=c++17 -Wall -Wextra -Isrc .scratch-1183-effects/main.cpp tests/artist126/material/a126_material_effects.cpp -o .scratch-1183-effects/effects.exe`.
Existing shared-header diagnostics remain. The test establishes that cancelled or stale
approval cannot authorize a replacement and that creating an approximation leaves the
source unchanged. The selective bake round verifies replacement publication. Independent
review, editor settings and prompt wiring, joined platform tests and the receiver matrix
remain pending.

Independent test engineers extended the focused suite. The combined Windows Clang C++17 group passed 232 checks with default flags and with -O1 -ffast-math. The Hub integration request includes the shared-file patch. Joined platform and native receiver checks remain open. See the material handoff for reviewed revisions, changes requested and evidence.
