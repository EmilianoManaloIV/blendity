# 1210: Blender scene bridge

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 055 belongs to blender.
- **Requirements:** R-04, R-06, R-11, Q-03 through Q-06
- **Decisions:** ADR 0055 (legacy mesh and deform framing), ADR 0123 (documentation fragments), ADR 0211/0212 (capability and ownership boundaries).
- **Implementation:** blender worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Preserve object data, collections, corner UVs, material slots and shared users. Verify orphan cleanup after Undo and reopen.

## Scope

Plan 055 covers blender scene bridge. Coordinate with 004 Capability exchange, 005 Revision rules. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`bridges/blender`, `tests/artist126/blender`, `stress/artist126/blender`, `tools/artist126/blender_checks`. Use only the relevant subset.

## Acceptance criteria

1. Preserve object data, collections, corner UVs, material slots and shared users. Verify orphan cleanup after Undo and reopen.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1210-blender-scene-bridge.md with the relevant guide changes under ADR 0123.

## Outcome

Record the revision, checks, reviewer and outstanding limitations before handoff.

### Receiver checks (ADR 0055)
Exercise apply.py and mesh_assets.py via bridges/blender tests. Preserve local and shared users, collection links and face assignments during a two-slot UV seam replacement. Reject a truncated or invalid update without leaving a temporary mesh. Account for stale RNA references after Undo, adoption after reopen and safe retirement of unused generated data only. Keep legacy packets compatible. Apply published revision rules where available. Run focused Python checks and provide a Blender fixture for Hub to execute.


### Implementer evidence

- `MeshData` validates vertex references, finite corner data and slot fields before `_stage_mesh` builds native data. `Applier.on_mesh` stages both mesh layers and materials before assigning the object data. `mesh_assets.owned_data` checks persisted binding markers on the object and mesh before disposal. Shared and artist-overridden datablocks are retained.
- `test_scene_wire.py` passed all eight cases with Blender 5.2's standalone Python interpreter and NumPy. Existing `tools/ll125/tests/1116/test_mesh_assets.py` passed four cases with the same interpreter. The existing 1115 unittest suite passed all 23 cases, including the mock timer material ownership exercise.
- Hub Blender execution remains pending for `tests/artist126/blender/scene_native.py`, including the staged-write failure, out-of-range slot refusal, material rename and local-copy protection after adoption, shared data, Undo and reopening. The fixture replays legacy packets. The sender-to-receiver room transfer and joined native/platform checks require the Hub.
- The bridge advertises no new scene preview or revision capability. A revision126 envelope presented as a legacy update fails before dispatch. The existing linked collection policy and legacy packets remain in use.
Clarification from 005 and transport. Reject a revision126 key on any incoming legacy frame, including malformed or null values, and flat control headers. No bound project/branch mapping or transient overlay exists. Keep accurate legacy messages and existing ll125 acknowledgements.
Review fixes. Reject header/rig mismatches before replacement. Stage rig-dependent work before retiring previous data, clean failed attempts. Scalar weights must not hash vertex coordinates.

- Rig review follow-up stages shape keys, weights and armatures before changing the live object. The native fixture checks six malformed rig inputs and an injected write failure against a working rig. A standalone regression verifies that scalar shape ownership compares key names without reading coordinates. All ten recorded mesh/LOD packets matched their slot and rig declarations, including two skins and two morph sets. Native rig execution remains pending with Hub.

- Rig policy recheck passed all 11 scene tests, four 1116 CPU checks and 23 1115 checks. Rig headers and attachment fields must agree. A truncated update leaves an earlier valid deferred mesh queued, and scalar weights outside the finite native float range are rejected before assignment.

- Deferred work review recheck passed all 13 scene CPU tests. A malformed slot cannot replace a valid queued rig. A failed native write for one deferred object is reported while unrelated pending objects continue.
Independent test-engineer scene_test and code-reviewer scene_review completed. Reviewer approved for Hub integration after the deferred slot and per-owner failure fixes. Final standalone rerun passed 13 scene tests and 46 historical 1115–1118 tests. Shared 1116 synthetic reopen fixture requires the wire declaration hunk sent to Hub in requests/blender.md. Commit ID recorded in returns/blender.md.
