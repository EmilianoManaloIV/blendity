# 1097: Unity return edits

- **Status:** in review
- **Authorization:** owner approved 1.2.5 rounds 1063–1142 via Hub
- **Requirements:** R-05, R-06, R-10, R-11, Q-03 through Q-06
- **Decisions:** ADR 0178, 0183, 0123, 0134
- **Implementation:** 1097 Unity worker
- **PR:** Hub

## Goal
Let a designer opt in to sending selected linked Unity changes for Blendity review.

## Scope
Capture local transforms, managed parents, camera, light and supported material parameters. Route compatible mesh and collider changes for review. Preserve prefab overrides and native assets. Sender approval, atomic Undo, ownership manifests and legacy snapshot application belong to the joined stack.

## Likely files
Editor/ReturnEdits.cs and companion metadata in bridges/unity/com.blendity.livelink, tools/ll125/tests/1097/ and changelog.d/1097-unity-return-edits.md.

## Acceptance criteria
1. Capture one bounded batch of changed fields with stable keys and original field revisions. No writes to Unity objects, prefabs or assets.
2. Disabled, stale, unsupported, duplicate and foreign bindings produce no new writes. Imported values and acknowledgements do not echo.
3. Preserve pending proposals over disconnect. Reconnect after conflicting offline edits, reject stale changes and undo one accepted batch without duplicates in joined tests.

## Tests and checks to run
CPU fixture for capture, rejection and retry. Hub runs Unity sandbox with 1069, 1082, 1091 and 1134, old peer, prefab, offline conflict and Undo, joined suites and stress.

## Risks and edge cases
Never derive persistent keys from hierarchy names. Revalidate ownership and field bases, limit work on the editor thread and exclude unsupported topology and external assets.

## Documentation to update
1097 fragment with supported limits.

## Outcome
Implemented on 439a18a3. From D:/blab/p125/1097 run pwsh -NoProfile -File tools/ll125/tests/1097/check.ps1. Independent test engineer /root/test verified 26 CPU assertions after a vertex-count fix. Final 30 passed including pose, late parent, stale baseline and consumed sequence regressions. Independent reviewer /root/review approved the fixes. Repeated with 1091 stream and MiniJson at 7faf00b2, which accepted announcement, edit base and acknowledgement samples. py tools/unity_meta.py --check and py tools/dev/changelog.py check passed. Generated metadata retains required spaces.

The connected inspector samples up to 32 selected objects per batch. Continuous mode samples transforms while the inspector runs. Stage offline edits before reconnect within the same Unity editor session. A changed origin can only adopt an unsent offline batch. Persistent assets, transient live_* scenes, unsupported topology and oversized batches are excluded. 1071 still needs a return channel and stable scene bindings. 1082 supplies concrete transform application only. Real Unity overrides, joined acceptance, Undo, packaging, stress and CI remain pending with Hub.
