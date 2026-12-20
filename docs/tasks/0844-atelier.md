# 0844: Drawing, texture and editor usability review

- **Status:** approved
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
Pending verification.
