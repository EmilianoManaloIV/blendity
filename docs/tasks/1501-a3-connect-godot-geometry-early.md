# 1501: Connect Godot geometry early

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task A3 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Connect Godot geometry early as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for A3 is the behavior below. Dependencies include C6, L1.
- Exclude publication, deployment and unrelated changes.

## Likely files
- bridges/godot/addons/blendity_livelink/{managed_geometry,link_client,link_applier}.gd and bridges/godot/managed_geometry_test.gd. Hub authorized descriptive names and adapter integration.

## Acceptance criteria
1. Verify shared resources and scene ownership survive save, reload and reconnect. Keep recovery files outside the import scan.
2. Preserve existing project data and unaffected behavior. Keep unpaired and untagged legacy geometry separate.
3. In a paired scene update one static ArrayMesh in place per meshSource and LOD. Retain placement-specific materials and children. Detach frozen and unlinked instances before follow updates. Reject malformed source and mode before mutation.
4. Exercise the paired receiver, disk save and reload, delayed and staged reconnect geometry and private recovery in a disposable Godot project. Use the existing revision126 admission and catalog, per L1, C6, C2 and L3 handoffs. Sender wiring belongs to the Hub.

5. Hub-approved repair after A4 and A3 test findings. Only the canonical placement updates existing shared geometry. Allow re-election on full frames, preserve frozen copies and reject stale follower deforms before changing shared arrays. Keep terminal copies isolated during staged replay. Block shared writes under a follower override without consuming the revision.

## Tests and checks to run
Exercise the acceptance case and a failure path in scratch. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1501-a3-connect-godot-geometry-early.md

## Outcome
- Local base 5e67f8624. link_client.gd _hello and _commit_stage use the paired offer and existing project_sync.gd prepare. managed_geometry.gd apply and reconnect handle scoped static meshes through link_applier.gd _on_mesh, _on_deform and _on_lodmesh.
- Static checks passed for the fragment and diff. Run godot --headless --path <scratch-copy> --script res://managed_geometry_test.gd under the Hub slot, plus project_sync_test.gd, project_catalog_test.gd and scene126_test.gd. Native acceptance remains unverified.
- L1 link_update.cpp frame currently derives meshSource per owner. Cross-placement producer identity and L3 instanceMode forwarding need Hub integration. The test supplies explicit shared source tokens. Existing project_catalog.gd folder resolves recovery from user://.
- Repair after independent A3 and A4 findings. managed_geometry_test.gd transitions covers follower replay, deform, override retry and re-election. Also copy tests/managed_terminal_replay.gd beside the fixture and run it in scratch. Static admission-order checks passed. Both native regressions remain unrun.
- Hub-approved review repair 5. Before changing renderer visibility, proxies or revision records, admit managed previews only on the active following canonical placement. Exercise stale follower, held and malformed routes, retry and visible restoration in A7 qualification, retaining terminal replay.
