# 1208: Godot scene bridge

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 053 belongs to godot.
- **Requirements:** R-04, R-06, R-11, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** godot worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Update nodes, surfaces, tangents, UVs, materials and physics shapes. Confirm owner records and scene edits survive reimport.

## Scope

Plan 053 covers godot scene bridge. Coordinate with 004 Capability exchange, 005 Revision rules. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`bridges/godot`, `tests/artist126/godot`, `stress/artist126/godot`, `tools/artist126/godot_checks`. Use only the relevant subset.

## Acceptance criteria

1. Update nodes, surfaces, tangents, UVs, materials and physics shapes. Confirm owner records and scene edits survive reimport.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Exercise link_applier.gd and mesh_assets.gd with a two-surface mesh, UVs and tangents, local material override, owned collision and unrelated child. Check replacement, rejected updates and saved-scene reconnect in bridges/godot tests. Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1208-godot-scene-bridge.md with the relevant guide changes under ADR 0123.

## Outcome

Implemented slot-aware replacement in link_applier.gd and accepted-update dispatch in link_client.gd. The mesh producer retains existing mesh/deform traffic. Use topology and vertex count for deforms and AC2 sequence checks for collision. No new capability is advertised. Reject unnegotiated revision controls and payloads before legacy routing, aborting incomplete snapshots. Check sparse LOD slot remapping for material propagation and texture channel compatibility. Check delayed and staged reimport, a temporarily absent slot, malformed GLB and deforms, and children under generated bodies. Static diff checks passed. Independent tests, review, native scene reload, joined builds and stress are pending.
