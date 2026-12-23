# 1137: Live Link editor journeys and accessibility

- **Status:** approved for dispatch
- **Authorization:** owner 1.2.5 plan, verification round 1137
- **Requirements:** R-01 docking, R-07 input access, Q-03 tests, Q-04 and Q-06 responsive cancellation, Q-05 undo. R-06 import fidelity stays with receiver tests.
- **Decisions:** ADR 0085, 0086, 0183
- **Implementation:** assigned verification worker
- **PR:** Hub integration

## Goal
Verify that designers can connect, diagnose, repair, compare, start and cancel a rebake and resolve conflicts across accessible Live Link layouts.

## Scope
Exercise the joined editor through a guided observation matrix and check recorded evidence offline. Exclude product edits, installation, renderer qualification and performance measurement.

## Likely files
- tools/ll125/usability/ including journeys.py, tests and operator guide

## Acceptance criteria
1. Cover keyboard and pointer, all five themes with grayscale inspection, narrow and wide docks at 100%, 150% and 200%.
2. Reject missing evidence, clipped decisions, inaccessible focus, color-only status, selection drift, unsafe cancellation and broken undo or recovery.
3. Separate synthetic checker tests from joined editor evidence. Preserve legacy peers, native overrides and unrelated data.

## Tests and checks to run
Python unittest discovery including negative and recovery traces. Hub runs joined editor and Live Link groups on Windows and Linux, responsiveness stress and full CI.

## Risks and edge cases
Missing peers, stale pictures, silent fallback and conflicting edits can resemble success. Require observed outcomes and review artifacts.

## Documentation to update
changelog.d/1137-editor-journeys-and-accessibility.md and operator guide.

## Outcome
Independent synthetic testing exposed picture drift outside the cancellation step. The checker now requires continuity throughout. Independent review cleared the guided audit and suggested excluding the fixture itself from recordings, now covered by regression. Joined recordings, editor groups, responsiveness and CI remain pending with Hub.

## Joined integration amendment
Approved Hub assignment on 48a814e1. Extend tools/ll125/usability with executable
measurement against the real joined Live Link workspace, including keyboard
navigation, pointer actions and recovery. Record observed controls and outcomes,
fail on missing signals, and keep automation separate from manual certification.
Use isolated scratch and CPU harness tests until Hub schedules native execution.
