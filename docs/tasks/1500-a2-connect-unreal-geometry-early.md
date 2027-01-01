# 1500: Connect Unreal geometry early

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task A2 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Connect Unreal geometry early as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for A2 is the behavior below. Dependencies include C6, L1.
- Exclude publication, deployment and unrelated changes.

## Likely files
- Unreal plugin private BlendityLinkApplier.h/.cpp, BlendityProjectSync.h/.cpp, BlendityProjectWire.h, Tests/BlenditySharedPreviewTest.cpp and bridges/unreal/tests/ProjectSync126.cpp. Hub assigned actual geometry integration and descriptive filenames. No shared registration.

## Acceptance criteria
1. Verify preview updates with shared meshes. Explicitly baked and disconnected packages remain independent.
2. At batch flush, same-level transient static mesh placements sharing the previous live preview follow the accepted replacement, preserving their components and transforms. Exclude other managed owners, local overrides and persistent actors. Preserve legacy input.
3. Reject mismatched L1 routing and invalid modes. Keep paired revision validation, transient preview ownership and explicit scene bake independent. Verify reconnect without granting saved refresh rights from inherited geometry.

4. Hub-approved repair after the A4 transition findings. A delayed follower proxy or final cannot displace a newer canonical body. Freezing the old canonical placement leaves its geometry intact when the next follower becomes canonical on a full frame. Verify the surviving followers and a native copy after promotion.

## Tests and checks to run
Run Blendity.LiveLink.SharedPreview, SceneBridge, paired project and scene bake checks in disposable Unreal projects under a Hub slot. Check malformed geometry, repeated updates, explicit overrides and persistent placements. No modeling operations change.

5. Hub-approved review repair 3 and 4. Exercise actual paired snapshot frames through Apply on connect and reconnect, including delayed GLBs after sync_end. Check source identity before freeze or unlink. Refused packets must allow a correct retry at the same revision.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1500-a2-connect-unreal-geometry-early.md

## Outcome
Local candidate on 5e67f8624. FBlendityLinkApplier::TrackPreview and FlushSharedPreviews propagate validated replacements at batch flush. FBlendityProjectSync::Deliver binds paired followers after State::read, holds frozen placements and persists unlink through State::save. Native copies use the exact prior transient object in the destination level. Placement-specific colliders require a private body because Unreal stores collision on the asset. LinkSceneBake.cpp stays unchanged.

Eight source guards passed with py bridges/unreal/tests/test_scene_bake.py. Native compilation and automation are pending a Hub slot. Blendity.LiveLink.SharedPreview drives Deliver directly, checks six placements, retained local copies, invalid input, two receiver transfers and an in-memory disconnected duplicate. This does not prove a package save and cold reopen. Run the real bake and disconnected reopen in A6. The sender still needs canonical shared IDs and L3 mode forwarding, with canonical geometry sent before followers and full frames for mode changes.
Repair after the cross-adapter review. Deliver suppresses follower proxies before Display can hide the current body. FollowPreview already rejects mismatched geometry and only copies from the live source. TrackPreview transfers exact transient copies on promotion from a held canonical owner. SharedPreview adds revisions 5 then 3, freeze and promotion from 17 to 18, rejoin of 19 and a subsequent edit. The test calls Deliver directly after the usual revision gate. Native execution still requires a slot.

Review repair 3 and 4 follows the joined sender in src/editor/livelink.cpp (submit_meshes, snapshot_meshes and worker direct delivery) and src/scene/link_update.cpp (routes and frame). FBlendityProjectSync::Consume admits one tagged snapshot per announced object, even after sync_end. Deliver compares detach requests with the source retained in FPreviewBinding. Blendity.LiveLink.ManagedSnapshot exercises Apply, paired reload, held copies, replay rejection and retry at revision 9. Requires -BlendityDisposableMaps. Native execution pending.
