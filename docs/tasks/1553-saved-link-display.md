# 1553. Save-only Live Link and Unity display refresh

- **Status:** in review
- **Authorization:** owner reports the model looks different in Unity and requests messages only upon scene save. Follow up on 1552 and ADR 0244 locally. No PR.
- **Requirements:** R-01, R-06, R-07
- **Basis:** private build 493296ee7422b8c137516c8f55f99ebf4581c0d6 plus reviewed test and documentation follow-ups.

## Goal and scope

Keep automatic pacing internal. Avoid work on empty queues and log spam from changing frame times. Save-gated clients must not receive scene updates on idle frames, camera movement, or unchanged saves. Preserve confirmed saved state on first connection, recovery, reverse save requests, acknowledgements and in-flight data. Verify Unity receives the actual geometry and invalidates its displayed mesh for changed uncharted assets. Preserve GUIDs, manual edits and lighting. Leave user scenes and protected omissions intact.

## Ownership and acceptance

Hub owns src/editor/livelink.cpp, tests/test_livelink.cpp, Unity LiveLinkWorld.cs and ManagedMeshTests.cs, evidence, staging and documentation. Test rapid frame-time swings, unsaved edits, resize, opening and no-op saves. Verify actual rendered triangles, existing link recovery, copied scene GUID, and both builds. Compare Sample Residence separately from synthetic fixtures. Coordinate independent tests and review. No overwrite of open editors.


## Local 1553 installation

Windows 1.2.7 Full and Lite installed from bff2812e7303d728b17a581c5b212cfb5c8f3f76. The acceptance run preserved 140 extras and passed launch, reconnect and windowed save/reopen. The previous installations and Unity bridge were backed up. Scenes unchanged. No PR.

Paired receiver regression passed 25 checks. Full Unity camera evidence in D:/m1553/Live.log shows 47199, 50365, 47199 and 47199 pixels with stable asset identity and zero messages on unchanged save. Verified on copies only.
