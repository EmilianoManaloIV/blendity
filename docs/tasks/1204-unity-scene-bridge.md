# 1204: Unity scene bridge

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 049 belongs to unity.
- **Requirements:** R-04, R-06, R-11, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** unity worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Bind stable IDs, submeshes, separate UV channels, materials, colliders and deletion to Unity objects. Preserve GUIDs and existing custom components on reconnect.

## Scope

Plan 049 covers unity scene bridge. Coordinate with 004 Capability exchange, 005 Revision rules. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`bridges/unity`, `tests/artist126/unity`, `stress/artist126/unity`, `tools/artist126/unity_checks`. Use only the relevant subset.

## Acceptance criteria

1. Bind stable IDs, submeshes, separate UV channels, materials, colliders and deletion to Unity objects. Preserve GUIDs and existing custom components on reconnect.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1204-unity-scene-bridge.md with the relevant guide changes under ADR 0123.

## Outcome

Candidate based on 727fe12. LiveLinkApplier checks saved IDs and mesh GUIDs at reconnect (ADR 0178), validates legacy scene targets before dispatch and compares the snapshot count from src/editor/livelink.cpp before pruning. LiveLinkColliderSets defers removal of omitted colliders until a complete sync. Explicit replacements and removals still take effect as received. This does not roll back earlier updates if a later frame fails.

ReplayTests adds ReconnectPreservesBothUvChannelsMeshColliderAndLocalComponents, CopiedLinksCannotCompeteForAnIdOrMeshOnReconnect and PartialSyncAndInvalidDeletesKeepTheLastColliderAndItsOwner. PowerShell Add-Type compiled the TwoSubmeshes helper with production GlbReader.cs and MiniJson.cs. ReadMesh passed both fixture variants for two submeshes, base UV and independent chart values where present. Roslyn parsed all three edited files without diagnostics. Unity EditMode, joined platform checks, stress, matrix replay and independent review remain pending.

### Unity checks
Exercise LiveLinkApplier and its persistence helpers under bridges/unity/com.blendity.livelink/Editor via Tests/Editor. Reconnect a two-slot mesh with distinct UVs and a local component, compare GUID and collider binding, delete its sibling without collateral loss. Reject stale or ambiguous ownership before mutation. Keep legacy sessions working. Avoid scene-wide scans during mesh edits. Hub reserves runtime replay, performance and stress checks.

The independent test engineer added LegacySyncChecksAllOwnersBeforePruningAnySibling. Standalone ReplayCheck accepted all 70 fixture messages after checking rejection of three unnegotiated revision126 edits. The sender still uses legacy scene snapshots without trusted project and branch IDs. Unity therefore omits geometry126 and collision126 and cannot consume revision previews or durable tombstones yet. Runtime and Editor assemblies compiled against the installed Unity 2022.3.22f1 and 6000.6.7f1 references using Roslyn without optional package defines. Static test compilation excluded AutoConnectTests and used a UnityTest attribute stand-in. These checks do not exercise Unity.

Independent reviewer scene_review approved the static changes with one minor finding. Both direct and reassembled updates now check the same revision marker. The additional single-chunk rejection passed with the 70-message replay.
