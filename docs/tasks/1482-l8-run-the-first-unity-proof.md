# 1482: Run the first Unity proof

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task L8 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Run the first Unity proof as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for L8 is the behavior below. Dependencies include A1, L1, L2, L3, L6 and C5. This receiver proof exercises the mesh wire contract. Sender integration, duplicate quarantine and history failure handling have separate owners.
- Exclude publication, deployment and unrelated changes.

## Likely files
- bridges/unity/ManagedMeshCheck/ owns prepare.py, test_prepare.py and ManagedMeshProof.cs with its Unity metadata. Stage the proof in a disposable package copy only. Reuse ReplayTests scratch setup and teardown. The Hub and A1 own receiver wiring.

## Acceptance criteria
1. Edit one shared wall repeatedly, disconnect during transfer, reconnect and reopen. One active linked mesh serves following placements. Frozen and unlinked copies stay unchanged.
2. Preserve existing project data and unaffected behavior.

## Tests and checks to run
Generate real GLB frames from C5 room127 wall mesh 0 and placements 10 through 15. Check binary framing offline. In a marked disposable Unity batch project, send L1 meshSource mesh_10 and L3 instanceMode over loopback. Require six initial followers, freeze 14, unlink 15, edit 10 twice, interrupt a third transfer and replay across two reconnects. Verify a stable shared asset GUID and geometry, retained copy geometry, components and placement counts through scene reopen. Native execution requires the Hub slot. No geometry operator changes.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1482-l8-run-the-first-unity-proof.md

## Outcome
The local proof uses C5 room127.prepare and geometry, A1 SyncScope.Hello and ManagedPlacement, and the existing LiveLinkClient and ReplayTests scratch fixture. The pairing follows ProjectSyncTests.PairedPreviewKeepsNativeMeshUntilExactAndProtectsOmittedOwners. LiveLinkStream.PendingBytes must contain the partial frame before FIN. WallState.Check checks the last complete geometry, stable GUID and single catalog entry, frozen and unlinked status, transforms and six local colliders, including after scene reopen.

With C5 available, py -B bridges/unity/ManagedMeshCheck/test_prepare.py -v passed three tests for full snapshots, edits and truncation, and refusal to reuse an existing directory. Roslyn syntax parsing passed. The joined package passed Unity 2022.3.22f1 batch EditMode with -nographics and -blendityReplaySdk none. D:/blab/p127/UnityProof/results.xml records all three selected cases passing with no skips, including the A1 managed case and R8 plain replay. The same run in unity.log lines 1936–2371 shows a stable GUID through reopen. The proof records earlier replay assets before import and requires exactly one new mesh plus the unchanged baseline.

Run py -B bridges/unity/ManagedMeshCheck/prepare.py NEW_DIRECTORY from the joined tree. Use the generated com.blendity.livelink as a testable local package in a fresh marked .blendity-smoke-project with no existing generated meshes. Set BLENDITY_MANAGED_MESH_PROOF to the absolute NEW_DIRECTORY and run the Unity batch EditMode filter Blendity.LiveLink.Tests.ReplayTests.SharedWallSurvivesInterruptedTransfer. Require a named passing XML result. A skip or syntax check alone cannot establish native behavior.
