# 1466: Map build and review ownership

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task C8 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Let the Hub assign each local task without competing writes and trace its prerequisites through combined review.

## Scope
- No prerequisites. Map all 80 entries of C:/blab/p127/plan.json at 5e67f8624. Distinguish approved prefixes from suggested paths and Hub-owned integration files.
- Exclude publication, deployment and unrelated changes.

## Likely files
- docs/testing/ownership127.md, docs/testing/ownership127.csv and tests/test_ownership127.py. Mirror the board to C:/blab/p127/ownership.csv and send the pre-edit notice and receipt to returns/.

## Acceptance criteria
1. Give every task a file owner and dependency list. Flag overlaps in startup, scene serialization, Live Link and shared panels before editing.
2. Preserve existing project data and unaffected behavior.

## Tests and checks to run
Run py -B tests/test_ownership127.py with the approved plan and external mirror. Check exact dependencies, unique paths, baseline anchors and overlap flags. Reject stale, missing and conflicting inputs in memory. No editor or geometry changes.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1466-c8-map-build-and-review-ownership.md

## Outcome
At 5e67f8624 plus local C8 files, returns/C8-api.md flagged four shared areas before board edits. See docs/testing/ownership127.md for symbols and receipt refinements. The command above with C:/blab/p127/plan.json and C:/blab/p127/ownership.csv passed four tests and matched 80 tasks, 167 dependencies and identical mirror bytes. No build or native slot used. Hub independent test and review pending before Q5.