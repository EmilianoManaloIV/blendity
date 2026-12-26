# 1180: Slot identity

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 025 belongs to material.
- **Requirements:** R-04, R-05, Q-03 through Q-06
- **Decisions:** ADR 0055 for Live Link, ADR 0212 for persistent identities and ADR 0123 for documentation fragments.
- **Implementation:** material worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Track material identity separately from display name or slot order. Swap two identical-looking materials and check both bindings.

## Scope

Plan 025 covers slot identity. Coordinate with 002 Room fixture, 003 Identity. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/material`, `tests/artist126/material`, `stress/artist126/material`, `tools/artist126/material_checks`. Use only the relevant subset.

## Acceptance criteria

1. Track material identity separately from display name or slot order. Swap two identical-looking materials and check both bindings.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1180-slot-identity.md with the relevant guide changes under ADR 0123.

## Outcome

Base revision: 727fe12adfed8370659e21271e9b94654251219c. Windows Clang 21.1.6 compiled the C++17 slot test in isolation and passed 16 checks in 2 tests. Changelog fragment audit passed. The Hub patch supplies persistent identity wiring. Joined Windows, Linux and four-receiver verification remains pending.

## Focused verification

Use src/editor/artist126/material/a126_material_slots.h and tests/artist126/material/a126_material_slots.cpp. Replace the sender lookup in `Link::Impl::material_key_of` with `bl::artist126::material::bind_material_key(materials, material_key, next_material, m, identity)`. The sender record gains a string `identity`. Supply the persistent source material identity from the identity integration, or pass an empty view for legacy sources without one. The existing wire key and slot list formats remain usable. Reject empty IDs, live duplicates and ambiguous expired records. Verify reversed same-name slots, shared source, Undo and renamed display. Run the focused C++17 group. Hub owns shared registration and joined editor checks.

Independent test engineers extended the focused suite. The combined Windows Clang C++17 group passed 232 checks with default flags and with -O1 -ffast-math. The Hub integration request includes the shared-file patch. Joined platform and native receiver checks remain open. See the material handoff for reviewed revisions, changes requested and evidence.
