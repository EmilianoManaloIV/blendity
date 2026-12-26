# 1330: Keep Unity Live Link connected after atlas refusal

- **Status:** in review
- **Authorization:** Hub assignment for owner-approved 1.2.5 blocker
- **Requirements:** R-05, R-11
- **Decisions:** ADR 0183 and 0213
- **Implementation:** undo1330 on 786c8b7e3
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)

## Goal
After a protected local lighting edit rejects an atlas, allow retry and selective clear with accepted assets and a retained material override.

## Scope
Distinguish the receiver's own undo group rollback from operator Undo and Redo. Preserve exact geometry checks and ownership. Hub handles native replay.

## Likely files
| Owner | Files |
| --- | --- |
| 1330 | Unity Editor/LiveLinkBulk.cs, tools/ll125/tests/1330, matching spec and fragment |
| 1329 (separate) | GlbReader.cs and missing UV controls |

## Acceptance criteria
1. Reproduce r4 with accepted assets, local material and edited lightmap scale/offset. Reject marker 14 without advancing revision or detaching. Restore scale/offset, accept 15 and clear only owner 10.
2. Preserve real Undo/Redo reconciliation, local materials and exact geometry checks.
3. Limit suppression to internal rollback, including exceptional exits.

## Tests and checks to run
Focused CPU C# regression and negative control, independent test then review, fragment and diff checks. Hub reruns Unity live and restart controls.

## Risks and edge cases
Unity broadcasts Undo callbacks to all watchers. Suppression must end immediately when the rollback returns or throws. Offline checks model callback timing.

## Documentation to update
Matching changelog fragment with README and usability entries.

## Outcome
LiveLinkBulk.cs scopes a shared depth counter to RevertAllDownToGroup in try/finally. WatchBulkUndo skips reconciliation during this call only. Operator events still run ReconcileUndo. No signature or slot checks changed.

PowerShell 7 tools/ll125/tests/1330/check.ps1 passed. With -Baseline (786c8b7e3) marker 15 failed with Reconnect after Undo. The harness compiles ApplyBulk, the watcher, reconciliation and the renderer guard with simulated Unity callbacks and page commits. It covers retained material, failed lighting and geometry checks, restored chart, peer, rollback exception and operator events. The nine 1320 ownership checks also passed. Independent CPU testing covered nested rollback, stale revision, same-revision retry, asset revision and subsequent Undo. Fragment validation passed for 184 fragments.

Hub must verify native callback timing, actual one-bit UV2 rejection, selective clear, Undo/Redo and restart in Unity at the joined revision. No live or release qualification claimed.

Independent review approved receiver blob 190144cd5. The harness models writes to owner 10 only, so its neighbor assertion cannot detect a production clear of owner 11. Hub must inspect both owners after clear and restart.
