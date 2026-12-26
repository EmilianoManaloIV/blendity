# 1402: Save the concurrent Godot room once

- **Status:** in review
- **Authorization:** Hub assignment under approved 1.2.6 plan 097
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** Existing Live Link and ADR 0123
- **Implementation:** godot1402 with independent testing and review
- **PR:** Hub integration pending

## Goal

Keep the Godot editor from starting another save while processing the final room request.

## Scope

Guard the disposable observer only. Preserve the existing evidence gates, product bridge and coordinator.

## Likely files

- tools/artist126/hub/four/godot1376/observer.gd
- tests/artist126/godot1376/test_save.py

## Acceptance criteria

1. Latch the terminal save before entering the editor API. Nested ticks must leave the request and evidence untouched.
2. Failure stops processing without publishing or retrying. Success finishes exactly once after save.
3. Retain all scene hash, native comparison and reopen checks.

## Tests and checks to run

Exercise nested and failed ticks on CPU, rerun lane and P4 tests, check fragment and staged diff. No engine launches or builds.

## Risks and edge cases

The editor pumps frames synchronously during save. Disabling future processing alone may miss a nested dispatch.

## Documentation to update

changelog.d/1402-godot-save.md

## Outcome

The run-b log showed 1,170 duplicate save tasks at observer.gd:116. A terminal guard now precedes the editor call. All 12 adapter and 15 P4 CPU tests passed. Native retry belongs to Hub.
