# 1502: Connect Blender geometry early

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task A4 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Connect Blender geometry early as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for A4 is the behavior below. Dependencies include C6, L1.
- Exclude publication, deployment and unrelated changes.

## Likely files
- A4 owns bridges/blender/blendity_livelink/{sync126,managed_geometry,apply}.py and bridges/blender/{test_managed_geometry,managed_geometry_native}.py. Hub owns sender and package registration.

## Acceptance criteria
1. Verify shared mesh data, linked copies, modifiers and local rigs. Preserve user-owned data when detaching or cleaning up.
2. Preserve existing project data and unaffected behavior. Require paired collection, owner, generated binding and catalog evidence before shared writes. Keep legacy packets compatible.
3. Consume L1 meshSource for base meshes and L3 instanceMode. Share compatible follow placements, detach frozen and terminal unlinked placements, and reject invalid routing or local rig conflicts. Preserve placement transforms and modifiers. Use the existing revision gates and C6 paired offer.

4. Hub-approved repair after independent verification. Accept a new canonical source on a validated full placement update after freeze. A follower packet, including deform, must not overwrite the active source. Retain tests/test_blender_managed_transitions.py unchanged.

## Tests and checks to run
Run isolated Python receiver tests and existing Blender policy tests. Exercise the paired room fixture in factory-startup Blender only during a Hub slot. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1502-a4-connect-blender-geometry-early.md

## Outcome
Implemented paired base geometry in Applier.on_mesh/on_deform, Mirror.revision and managed_geometry.install. Compatible position changes keep the mesh ID. Layout changes stage a new mesh, rebind verified placements and leave unknown users untouched. Archived placements retain a snapshot until the next full packet after restore.

The independent transition suite initially reproduced the rejected source election and stale follower overwrite. Full updates now rebind the addressed placement to its newly elected group. Only the canonical placement updates an existing active mesh. Follower-first delivery, deform and layout replay are covered.

Offline Python with NumPy passed 99 checks. Run tests/test_blender_managed_transitions.py (3), bridges/blender/test_managed_geometry.py (8), unittest discovery under tests/artist126/{blender,syncblender,pairblender,catalogblender} (39, 18, 6, 21) and tools/ll125/tests/1116/test_mesh_assets.py (4). Python parsing and git diff --check passed. The focused fixture doubles Blender RNA and allocation. No native claim.

Pending Hub slot for bridges/blender/managed_geometry_native.py and joined L1/C6/L3 sender checks. Independent tests and review remain with the Hub. Native copies without a verified placement record retain original data on full replacement. Duplicate owner IDs inside the mirror still trigger the existing reconnect safeguard.