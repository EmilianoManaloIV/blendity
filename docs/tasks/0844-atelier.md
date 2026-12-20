# 0844: Drawing, texture and editor usability review

- **Status:** in review
- **Authorization:** Owner assignment, separate follow-up to #544.
- **Requirements:** R-02, R-07, R-08
- **Decisions:** ADR 0123, 0134
- **Implementation:** Hub integration, independent feature owners and review.
- **PR:** pending

## Goal
Measure editor workflows alongside the drawing and material changes. Remove misleading entry points and resolve usability regressions.

## Scope
Run the live interface sweep, static checks and quick workload comparisons on scratch data. Keep installation and release work separate.

## Likely files
src/editor/lessons.cpp, tests/test_main.cpp, docs/PRIVACY.md, docs/decisions/README.md and focused checks as indicated by the audit.

## Acceptance criteria
1. Visible drawing and material instructions match the actual entry points.
2. Exercise the new controls, keep coverage and existing audit thresholds.
3. Report performance by workload, with no inferred application-wide speedup.

## Tests and checks to run
Windows and Linux editor, HCI, assets and drawing groups, quick stress comparisons, documentation and changelog checks.

## Risks and edge cases
Small screens, high scale, dependency-free builds, offline use, busy workers and noisy elapsed time.

## Documentation to update
Learn, privacy, decision index and changelog.d/0844-atelier.md.

## Outcome

Compared ce0c72f9 with the joined Windows editor at ecc4309f. Across three sizes, two themes and two scales the live sweep changed from 33 clipped labels across 13 controls to zero. Both Windows variants passed. Existing narrow X, Y and Z handles remain flagged. The Network width test measures the actual label and padding (139 pixels here) and preserves the saved split after a click. Independent review also identified a short inspector and an idle redraw after leaving Draw. Both were corrected. Static coverage found 400 entries with none empty. The quick workload runs shared CPU time with other verification and only support functional comparisons.

Final editor groups passed 5,145 checks on reduced Windows, 5,156 on full Windows and 5,164 on Linux. The corresponding collaboration groups passed 2,488, 3,139 and 2,488 checks. Linux also passed sketch (542), assets (3,797), Blockout (16,825) and HCI (2,209). The 12 paired quick sections completed in both builds, including 708 operations per build.
