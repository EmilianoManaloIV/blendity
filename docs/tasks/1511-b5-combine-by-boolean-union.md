# 1511: Combine by Boolean union

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task B5 for local implementation
- **Requirements:** B-01, B-02, B-03, Q-01, Q-03
- **Decisions:** Reuse ADR 0128 and ADR 0129, no new solver or persisted state.
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Combine by Boolean union as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for B5 is the behavior below. Dependencies include B4.
- Exclude publication, deployment and unrelated changes.

## Likely files
| Owner | Files | Boundary |
| --- | --- | --- |
| B5 | src/scene/blockout_union.h, src/scene/blockout_union.cpp, tests/test_blockout_union.cpp, this spec and matching fragment | Scene snapshot, worker union and guarded application only |
| B4 | src/scene/blockout_compound.* | Consume whole-selection preflight read-only |
| Hub | Build and test registration, editor jobs, chooser, command, selection, undo and Learn | Shared wiring outside this task |

Use the current evaluated meshes with the existing Manifold Boolean operation.
Transform to a common frame, preserve material slots and correct mirrored winding.
Keep child objects with their original roots. A successful apply creates one ordinary
mesh and deactivates the roots in place. Refuse unavailable exact support, incomplete
builds, malformed geometry and stale results before changing the scene.

## Acceptance criteria
1. Check intersecting and invalid solids. Preserve hidden originals. Verify holes, normals, material assignments and failure rollback.
2. Preserve existing project data and unaffected behavior.

## Tests and checks to run
Check volume, edge closure, signed winding, a through opening, material provenance, unchanged backups, invalid geometry, stale edits and Lite refusal in tests_blockout_union. Hub runs blockout and editor groups and blockout stress in scratch on joined Windows and Linux candidates.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1511-b5-combine-by-boolean-union.md

## Outcome
Local candidate on 5e67f8624. See src/scene/blockout_union.cpp for capture, solid,
operand and guarded apply. Mesh pieces backed by external objects are refused because
Editor::update_blockouts only suppresses those sources for active owners. Separate
children remain with the backups. The Lite build follows meshops::boolean_available.
tests/test_blockout_union.cpp contains four cases. The fragment audit passed with
471 fragments using py tools/dev/changelog.py check. Native verification, editor
wiring, independent testing and review remain with the hub under the resource schedule.
