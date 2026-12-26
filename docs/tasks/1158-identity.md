# 1158: Identity

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 003 belongs to identity.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** identity worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Define project, branch, scene, object, component and asset identities. Duplicate and rename without changing which object receives the next update.

## Scope

Plan 003 covers identity. Coordinate with None. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/identity`, `tests/artist126/identity`, `stress/artist126/identity`, `tools/artist126/identity_checks`. Use only the relevant subset.

## Acceptance criteria

1. Define project, branch, scene, object, component and asset identities. Duplicate and rename without changing which object receives the next update.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1158-identity.md with the relevant guide changes under ADR 0123.

## Outcome

The identity handoff records the candidate, independent checks and review. Hub still owns the joined editor and receiver runs.

## Focused verification
Apply ADR 0212 and ADR 0221. Use a126_identity*.h/.cpp under the assigned source directory and a126_identity*.cpp under the assigned tests directory. Run isolated C++17 tests with test_common and changelog check. No geometry, frame polling or UI change. Hub owns joined builds, live endpoint tests, shared wiring and guides.
4. Check token bounds, case and invalid input, branch/project/scene isolation, placement duplication with shared assets, stable keys through rename and relinking, distinct component and asset keys and compatibility with existing persisted producer IDs. Reject duplicate ID reuse.
5. Hub expanded ownership before commit. Include src/scene/scene.h, src/scene/scene_io.cpp and src/scene/material.h for persistent scene owner allocation floor and Material::live_link_id. Check duplicate, delete greatest owner and reopen, legacy inputs, material creation, shared references, Undo, .mat reload and independent copies. Preserve existing file readers and value-only comparisons. Hub wires Editor::restore_state. Physics storage follows the supplied hunks.
6. Include the shared scene.h storage requested by physics 078 and 079, with zero defaults for stair_choice and collision_timing, CompoundColliderComponent field reflection, and no automatic creation. Hub owns ColliderComponent reflection in scene.cpp.
7. Review fixes cover cold-cache legacy and foreign fallback ownership, independent byte copies, and preserving the allocator at its wire limit. Reject ambiguous linking without damaging the original files.
8. Check actual resolved inline and file material ownership together after relinking and on refreshed scene publication. Mixed duplicate claims must not reach the sender.
