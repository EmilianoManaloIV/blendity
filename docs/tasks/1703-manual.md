# 1703: Align the manual with drawing retirement

- **Status:** in review
- **Authorization:** Owner requested removal of drawing and repair of test failures.
- **Requirements:** R-03 and R-07
- **Decisions:** ADR 0255
- **Implementation:** Implementer, with native checks by the Hub
- **PR:** #557

## Goal
Correct the retired 2D drawing tutorial and lesson citation in the user manual.

## Scope
- In: the manual's pen, modeling, camera, VR, console, tablet and paper references.
- Out: program behavior, tests and other manuals.

## Likely files
| Owner | Files |
|---|---|
| Manual implementer | `docs/MANUAL.md`, this spec and `changelog.d/1703-manual.md` |
| Hub | Windows and Linux verification |

## Acceptance criteria
1. Remove instructions for retired 2D controls from the manual.
2. Preserve supported 3D modeling, texture painting and VR tools. Explain legacy artwork.
3. The existing manual lesson test in `tests/test_editor.cpp` passes unchanged.

## Tests and checks to run
- Match the manual's Learn references to the lesson registry and check the 13 numbered chapters.
- Run the existing `docs: the manual has its 13 chapters` test on the joined builds.
- Geometry stress is inapplicable to documentation.

## Risks and edge cases
Distinguish saved scene sketches from existing paper files. Preserve the Board, Sequencer and VR workflows and the camera and texture features.

## Documentation to update
Update the user manual and `changelog.d/1703-manual.md`. ADR 0255 covers the existing design.

## Outcome
A source check matched all 39 citations against `src/editor/lessons.cpp`, found all 13 numbered chapters and confirmed the README and lighting guide links. The old reference to Drawing in Perspective was the sole missing citation before the repair. The unchanged manual test passed on Windows Full (five checks in win1703.log) and Linux (audit1650/linux1702.log). Independent review approved the correction.
