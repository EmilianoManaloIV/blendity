# 1535: Review the combined revision

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task Q5 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Review the combined revision as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for Q5 is the behavior below. Dependencies include C8, Q3, Q4.
- Exclude publication, deployment and unrelated changes.

## Likely files
| Owner | Files | Integration |
| --- | --- | --- |
| Q5 | tools/verification/review127.py, tests/test_review127.py, tests/test_joined_launchers127.py, this spec and matching fragment | Read-only audit. No shared edits. |
| Hub | Joined tree, run logs and independent review | Handle conflicts, registration and reruns before Q6. |

## Acceptance criteria
1. Resolve discrepancies, rerun affected checks and obtain independent evidence-based review. Recheck the final combined source, documentation and upgrade path.
2. Preserve existing project data and unaffected behavior.

## Tests and checks to run
Run py -B tests/test_review127.py on scratch fixtures. Check changed, missing and repeated inputs, registration, incomplete review and unresolved findings. Run py -B tools/verification/review127.py ROOT [REVIEW.json] [--pin FULL_GIT_TREE_OR_COMMIT] against the joined worktree. Compare the C8 board with joined specs and fragments through Q5. Identify new test functions missing from the runner. Under the approved repair, check each Q2/Q3 launcher selects the group that calls its fixture, retain the independent intercepted-launch tests and rerun against joined registration. Pin local source, documentation and upgrade code including uncommitted changes. The Hub schedules affected groups and native runs.

The optional scratch JSON has authors (contributor names), reviewer, verdict (approve), findings (array of objects with issue, resolution and reruns naming affected checks), and checks keyed by the required names printed by the audit. Each check records candidate, status (passed), log (relative to the JSON) and sha256 of that nonempty file. Use the original Q3 artist_flow127.py output and Q4 native127.py compare JSON for Q4-ENGINE, plus native127.py trial completed.json for room-ENGINE and qualify-ENGINE for each engine. Use separate log files under the review directory outside the checkout. Include source and documentation review notes, a scratch upgrade and recovery log and the independent verdict. Cover direct and Hub opening of a missing preferred version, cancel, explicit skip, backup, restore and reopen. Check the installation and optional library controls against the brief. Verify actual room and reference assertions in the native logs even when the command exited successfully. Include additional named checks for affected reruns. Preserve unavailable cases as unverified. A complete index only establishes file integrity and recorded coverage. The Hub and independent reviewer must verify log contents, actual independence, resolution and final candidate before signoff.

### Approved independent review repairs 3 and 4
Index plan-ENGINE, runs-ENGINE and capabilities-ENGINE as separate checks with the original Q1 plan, raw runs and observed C6 booleans sent to native127.compare. Recompute each report and reject missing fields, altered measurements or exceeded budgets. Index connected-unity (Q4 completed.json), Q2-receipt and Q2-capture0 and Q2-capture1 (connected/receipt.json and connected/capture0.json and capture1.json). Keep the original trial directory layout including desktop and standalone_vr room.scene and Blendity.settings files. Verify runtime, candidate, capture hashes, stage identities and Q2 placement checks against C5. Inspect the actual binary and input provenance and logs independently.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1535-q5-review-the-combined-revision.md

## Outcome
The read-only audit and thirteen scratch cases are ready for independent testing. The Q3 and Q4 producer directories supplied artist_flow127 and native127 via PYTHONPATH before integration. A read-only check of matches_pin against the 4,812 tracked nonprivate paths at 5e67f8624 passed. A partial Hub audit exposed a 1.2.6 VERSION and missing task inputs. Private test helpers in anonymous namespaces were initially flagged and the corrected registration scan passed that regression.

The original joined launchers selected blockout and artist_flow127. The independent intercepted launches failed 2/2. The Q2 and Q3 producer repairs selecting p127_connected_room127 and p127_artist_flow127 passed both unchanged tests against verify/tests/test_main.cpp. The audit now checks the literal subprocess group and matching call in kTestGroups. The unrefreshed verify checkout correctly reports both mismatches. Repeat on the refreshed join.

Review findings 3 and 4 reproduced missing connected coverage and accepted measurement summaries without values. The repaired checks replay native127.compare and connected_room127.validate, verify staged files and reject missing or stale artifacts. Thirteen offline tests and both intercepted launchers passed against the candidate. The joined audit remains incomplete.

No combined signoff. Hub must freeze the joined tree, run Q3/Q4, verify the upgrade path, resolve findings, rerun affected checks and obtain independent review before Q6. These checks inspect evidence and never start native applications.
