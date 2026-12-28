# 1085: Bake inspector and controls

- **Status:** approved for dispatch
- **Authorization:** owner-approved 1.2.5 plan, 1085 on 439a18a3
- **Requirements:** R-01, R-07 Live Link controls, R-06 preserve existing exchange, Q-03 tests, Q-04 and Q-06 snapshot display and cancel, Q-05 no scene edits
- **Decisions:** ADR 0055, 0106, 0183
- **Implementation:** assigned worker
- **PR:** Hub integration

## Goal
Inspect a mixed selection, reveal skipped objects and deliberately request a supported bake.

## Scope
Display upstream routing and chart results, stale reasons, direct policy, estimates and job status. Emit scoped requests. Workspace 1083 owns editor hooks. Workers own validation, execution, persistence and undo. No new transport or automatic jobs.

## Likely files
src/editor/ll125/ll125_bake_ui.{h,cpp}, tests/ll125/test_1085.cpp

## Acceptance criteria
1. Identify each room and show source, route, UV2, resolution, stale reason, direct policy, estimate and conflicts. Explain skips and return their reveal identity.
2. Never start work on inspection. Require explicit approval tied to the selected replacement. Reject stale actions after switching scope.
3. Show progress and Cancel for active jobs. Recovery clears approval and preserves authored data.

## Tests and checks to run
Mixed eligible and skipped rooms, conflict rejection and confirmation, cancellation, stale revision and reconnect in group ll125_1085. Hub runs joined editor, responsiveness stress and platform suites.

## Risks and edge cases
Unknown capabilities, missing revision, unsupported routes and empty selection must fail closed. Keep heavy work outside drawing.

## Documentation to update
changelog.d/1085-bake-inspector-and-controls.md

## Outcome
Pending independent checks and joined verification.
