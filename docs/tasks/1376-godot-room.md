# 1376: Observe Godot in the concurrent room trial

- **Status:** in review
- **Authorization:** Owner approved 1.2.6 plan 097 and Hub assigned lane 1376 in four-lanes.md
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** Existing Live Link and ADR 0123. No product changes.
- **Implementation:** godot1376 with independent testing and review
- **PR:** Pending Hub integration

## Goal

Witness Office Ceiling updates and editable stair removal in a disposable Godot 4.7.2 editor sharing one sender with the other three editors.

## Scope

Implement the four1374 adapter and native probe. Hub owns sender, process supervision, selective reconnect schedule, slow relay and cross-editor checks. Exclude production edits and live execution in this round.

## Likely files

- tools/artist126/hub/four/godot1376/adapter.py, observer.gd and README.md
- tests/artist126/godot1376/test_adapter.py

## Acceptance criteria

1. Stage only fresh scratch projects and reuse the saved one only for offline reopen. Bind atomic reports to phase, editor process, run and connection.
2. Observe native ownership, full texture regions, geometry, slots and UV channels through changes, selective reconnect and deletion. Preserve unaffected surfaces and reject surviving helpers.
3. Compare saved scene in a new offline editor and a fresh final import. Reject stale or incomplete evidence. Document watchdog and slow-reader dependencies.

## Tests and checks to run

Run focused offline Python tests, existing Godot room regressions, staging checks and git diff --check. Defer engine and joined acceptance runs to Hub.

## Risks and edge cases

A quiet socket can precede an update. Wait for native content. A fresh import lacks deletion history. Compare native state independently of process-local IDs.

## Documentation to update

Lane README and changelog.d/1376-godot-room.md.

## Outcome

Implemented the Godot lane. Independent offline testing passed 11 lane controls and 15 existing P4 tests on Windows. Review identified the API version format mismatch. The corrected suite also checks release and development version rejection. Hub still needs to run the joined trial. No engine launch, rendered comparison, GPU or live acceptance in this round.
