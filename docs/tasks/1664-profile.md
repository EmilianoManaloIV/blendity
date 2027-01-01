# 1664: Load Live Link texture settings before the first scene save

- **Status:** in review
- **Authorization:** Owner requested verification and fixes during decal and Live Link testing.
- **Requirements:** R-04
- **Decisions:** None needed
- **Implementation:** Project implementer
- **PR:** Pending

## Goal
Load the existing engine texture profile when Live Link starts in an unsaved scene.

## Scope
Move profile initialization ahead of the saved-scene check. Keep the save-job guard and existing data formats.

## Likely files
- Implementer owns `src/editor/livelink_window.cpp` (`Editor::livelink_tick`) and the changelog fragment.
- The independent test engineer checks `tests/test_export_session.cpp`.

## Acceptance criteria
1. An unsaved editor loads the existing engine texture profile on starting Live Link.
2. Reload Profiles refreshes it and reset clears it.
3. No scene geometry can leave before a successful save. Keep the save-job guard.

## Tests and checks to run
Preserve the existing test “Reload Profiles replaces cached Hub settings without restarting Live Link”, which failed in `linux-all.log`. The hub owns builds and scratch tests on Windows and Linux. No geometry stress section applies.

## Risks and edge cases
Check that waiting for the first save still blocks dispatch and that a damaged profile holds texture copies.

## Documentation to update
Record the fix and verification in `changelog.d/1664-profile.md` with README and usability entries.

## Outcome
Source inspection confirmed the order in `Editor::livelink_tick` at lines 786–793 and 843. The save-job guard precedes profile loading and the saved-scene check precedes dispatch. Hub verification and independent review are pending.
## Verification
Full and Lite passed the 20 profile checks each, Linux passed Reload Profiles (linux1664.log) and the independent two-client saved positions check (guard1664.log, 25 assertions). The earlier 200-wall history failure is tracked separately in 1665. Review approved.
