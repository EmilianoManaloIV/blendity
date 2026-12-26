# 1290: Pair Godot Live Link with a saved Blendity project

- **Status:** in review
- **Authorization:** Owner-approved 1.2.6 tasks 005, 020–040 and 049–056, Hub wiring 1290
- **Requirements:** R-04, R-06, R-11, Q-03 through Q-06
- **Decisions:** ADR 0055, ADR 0212
- **Implementation:** syncgodot implementer, independent tester and reviewer
- **PR:** Hub integration pending

## Goal
Let an artist pair a Godot destination explicitly and keep its last complete data while newer revisions arrive.

## Scope
Godot receiver only. Preserve unpaired delivery. Exclude reverse edits for deletion, purge, deployment and sender code.

## Likely files
- bridges/godot/addons/blendity_livelink/link_client.gd, project_sync.gd, project_display.gd, link_applier.gd and plugin.gd
- bridges/godot/project_sync_test.gd and README.md

## Acceptance criteria
1. Local pairing gates offers. Reject mismatched project, branch, scene, session, peer, owner or revision.
2. Keep display previews out of saved resources and physics. Check source slots, UV and material token and map binding before replacement. Leave unsupported lanes on exact delivery.
3. Reconcile native ownership across snapshots without discarding missing or local data. Require local authority for archival. Reject stale resurrection.

## Tests and checks to run
Exercise the client with dedicated snapshot, preview, final, mismatch, ownership and deletion fixtures. Check diffs and static syntax locally. Hub runs Godot and joined acceptance.

## Risks and edge cases
Session key reuse, interrupted snapshots, shared materials, edited overrides and delayed finals after deletion.

## Documentation to update
Godot setup and changelog.d/1290-godot-project-sync.md.

## Outcome
The paired receiver checks a locally configured scope and persists inventory and revision barriers with the scene. Missing local owners pause for Restore or Unlink unless automatic restore was enabled at both ends. Two-way falls back to protection. The paired profile uses standard materials and does not request optional descriptor, lighting, bake or reverse extensions.

A fresh test engineer supplied project_sync_test.gd. Independent review found scene rename and tombstone handling errors. After fixes and further tests for key reuse and alpha, the reviewer approved tree 4ce7c431. The native C++ parser accepted the 469-byte hello fixture and three revision records round-tripped. Two offline Godot capture verifier tests, lexical balance and preload checks, diff and changelog checks passed.

Hub must run the native replay, editor dock, save/reopen, real sender, render and stress checks. No Godot engine run or live project changes in this round.
