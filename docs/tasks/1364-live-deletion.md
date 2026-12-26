# 1364: Verify Live Link deletion targets

- **Status:** in review
- **Authorization:** Owner-approved 1.2.5 via Hub target1364 assignment, audit470b P1 at f2c38fbed.
- **Requirements:** Q-03, tasks 1130 and 1353
- **Decisions:** ADR 0123. No wire format change.
- **Implementation:** Assigned planning task across capture and qualification, then independent testing and review
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555) via Hub

## Goal
Prevent an unrelated deletion from earning live replay credit after a wire checksum refresh.

## Scope
- Check standalone wire and driver captures including qualification. Keep raw evidence read-only.
- Exclude engine changes, new captures, builds and publication.

## Likely files
- tools/ll125/live/{verify,driver,audit_driver,normalize,test_live,test_relay}.py and README.md
- tools/ll125/qualification/{live_fixture,test_live_replay,live_replay}.py and independent tests under tests/

## Acceptance criteria
1. Require a single deletion of the recorded victim after the deletion checkpoint on the final connection. Reject ambiguous IDs, missing targets, wrong targets, early or extra deletions even with refreshed digests.
2. For driver captures require agreement with sender IDs and a fresh audit_driver audit. Reject missing raw inputs and inconsistent retained audit results.
3. Preserve valid standalone and real historical driver replay, existing matrix and digest checks.

## Tests and checks to run
Windows CPU live and qualification discovery, historical q7fed read-only replay, independent tests then review, fragment and diff checks. No geometry stress applies. Hub owns joined gates.

## Risks and edge cases
Reconnect splits the wire across sessions. Python boolean and floating point values can compare equal to integer IDs. Preserve direct non-wire handling.

## Documentation to update
Live replay instructions and changelog.d/1364-live-deletion.md.

## Outcome
- verify.check_frames checks integer victim identity. check_wire enforces timing and multiplicity. check_driver compares sender IDs, reruns audit_driver.audit with strict receipts and compares any saved scene result.
- Windows py -3 -B -m unittest discover under tools/ll125/live passed 13/13 and tools/ll125/qualification 39/39. Independent tests/ll125/test_1364.py caught a retained floating-point inspection count comparing equal to an integer. After comparing serialized JSON, independent tests passed 4/4 and test_live_replay.py passed 7/7. The latter changes the target and refreshes the digest on both session layouts.
- Read-only qualify.producer_rows replay of q727, q786 and q7fed checked matrices passed 40/40 each at their original revisions. A temporary Mansion copy with Unity target 13 changed to survivor 12 and a refreshed digest failed verify and audit_driver. Historical captures give no release credit for a new revision.
- Hub must rerun fresh joined wire verification, driver audits and qualification before release.
- Review found that alternate CLI paths could audit different wire or gallery inputs. Replay now passes both selected paths to audit_driver.audit. Its standalone defaults still use the original driver layout.
