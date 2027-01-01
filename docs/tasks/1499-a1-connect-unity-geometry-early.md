# 1499: Connect Unity geometry early

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task A1 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Connect Unity geometry early as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for A1 is the behavior below. Dependencies include C6, L1, R8.
- Exclude publication, deployment and unrelated changes.

## Likely files
- bridges/unity/com.blendity.livelink Editor/LiveLinkManagedMeshes.cs, LiveLinkApplier.cs, LiveLinkWorld.cs, LiveLinkRecovery.cs, LiveLinkPreview.cs, SyncScope.cs, Runtime/BlendityLink.cs and Tests/Editor/ManagedMeshTests.cs. R8 owns VRChat. The hub owns replay registration.

## Acceptance criteria
1. Exercise managed mesh updates on a disposable Unity project. Confirm stable asset identifiers, shared references and explicit VRChat behavior.
2. Verify paired static mesh and LOD sharing by meshSource, in-place edits, freeze, resume, terminal unlink and rejection of unrelated references. Keep legacy and unpaired ownership checks. Preserve existing project data and unaffected behavior.

3. Hub-approved repair after the A4 findings. Reject stale follower updates after a newer canonical edit. When the source freezes, allow its verified follower to take over on a full frame. Preserve the GUID, frozen geometry and unrelated placements.

4. Hub-approved review repair (L1/L3 finding 4). A surviving borrower must accept a full self-source update after inventory omission or removal. Preserve the previous asset and each peer until its own verified update. Refuse a local replacement.

## Tests and checks to run
Exercise the acceptance case and a failure path in scratch. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1499-a1-connect-unity-geometry-early.md

## Outcome
LiveLinkManagedMeshes.ManagedPlacement (partial LiveLinkApplier) binds a paired static follower after CheckedMeshSlot and MatchingMesh. BlendityLink keeps borrowed GUIDs separate from MeshAssetGuid. LiveLinkRecovery.CanUpdate accepts only verified followers and their generated colliders. Existing StoreMesh preserves the asset on replacement.

ReplayTests.ManagedMeshesKeepIdentityAndOnlyUpdateExplicitFollowers covers the GUID and local file ID, repeated edits, stale frames, unrelated users, LODs, detach and resume. Roslyn parsed 49 C# files without syntax errors. Native verification awaits the hub slot, joined R8 RecordedSessionLeavesTheScene and L8 SharedWallSurvivesInterruptedTransfer. L1 link_update::frame still needs the hub to supply shared placement mapping and L3 modes. Bind source and followers before sending freeze or unlink. PromotePlacement transfers the verified slot after the previous source freezes. NativeMesh.pathOwner preserves its creation path. Added revision 5 versus 3, stale handoff 4, freeze 6, promotion 7 and resume 8 to the same replay case.

The joined candidate registers this case. The review repair uses LiveLinkManagedMeshes.StartIndependentSlot to create a fresh resource after a route split or loss of the source. VerifiedBorrow checks the actual old asset before replacing a peer reference. The same replay now includes live split 9, inventory omission 10, successor and peer updates 11â€“13, deletion 14 and second election 15. Native rerun pending. The earlier L8 proof predates this repair.
