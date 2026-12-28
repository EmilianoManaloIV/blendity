# 1301: Native modeling command refusals

- **Status:** in review
- **Authorization:** Owner-approved 1.2.6 plan 084, Hub wiring.json assignment 1301 for win4.
- **Requirements:** R-01, R-02, R-07, Q-03 through Q-06 per task 1239
- **Decisions:** none needed
- **Implementation:** fixmodeling integration worker with independent testing and review
- **PR:** Hub integration pending

## Goal
Verify that refusing an unavailable modeling command leaves Undo, history and geometry intact. Win4 failed two combined assertions at lines 137 and 206 of the search test.

## Scope
Trace the real editor frame and command path. Correct modeling behavior or fixture timing as warranted. Preserve unrelated wiring, Undo semantics and existing checks.

## Likely files
- tests/artist126/modeling/a126_modeling_search_test.cpp
- src/editor/command_palette.cpp if dispatch is responsible

## Acceptance criteria
1. F3 through rejected Enter preserves Undo depth, command history and the cube face count for unavailable Poke Faces. Escape cancels.
2. Recheck selection on Enter. Refusals retain their explanations and history. Enabled Poke adds three faces and Undo restores the cube.
3. Exercise every existing refusal query with its original checks intact.

## Tests and checks to run
Run focused CPU modeling tests where possible and check the diff and fragment. Hub owns joined Windows and Linux builds and editor stress. No geometry algorithm changes planned.

## Risks and edge cases
Separate setup effects from F3 and Enter. Check the first refusal and subsequent attempts independently.

## Documentation to update
changelog.d/1301-modeling-refusals.md

## Outcome
Reproduced both failures in the win4 a126_modeling group (185 checks, 2 failed).
Cube creation queues a labeled change (src/editor/editor.cpp lines 5003 and 2437-2438).
The first frame commits it (lines 933-936). Disabled commands return before history
mutation (src/editor/command_palette.cpp lines 318-326). Both tests now commit and
verify the setup step before F3. The production path remains unchanged.

The revised translation unit compiled with MSVC 14.51 without optional libraries.
Joined Windows and Linux runtime checks, editor stress and CI remain with Hub.
The independent tester reproduced both baseline failures, traced the frame and palette paths and passed MSVC syntax verification.
