# 1086: Compatibility and repair report

- **Status:** approved for dispatch
- **Authorization:** owner-approved 1.2.5 Live Link plan, Hub assignment 1086 on 439a18a3
- **Requirements:** R-01, R-07 workspace data and actions, R-06 exchange diagnostics, Q-03 tests, Q-04 and Q-06 on-demand work, Q-05 read-only
- **Decisions:** ADR 0055, 0183, 0123
- **Implementation:** workspace task 1086
- **PR:** Hub integration pending

## Goal
Explain what happened to each requested feature on a destination profile and how to investigate or repair it safely.

## Scope
- In: CPU report model, local object links, suggested actions and path-free text export for workspace and comparison consumers.
- Out: window and command wiring, running repairs, file writes, modifying projects or protocols. The caller supplies fresh per-session observations.

## Likely files
- src/editor/ll125/ll125_diagnostics.h and .cpp
- tests/ll125/test_1086.cpp

## Acceptance criteria
1. Preserve request order, profile and affected local object links across all six outcomes. Only verified exact results are green.
2. Unavailable renderer and missing map each have a distinct remedy even together. Legacy, busy, unsupported, invalid or unverified inputs cannot pass as exact.
3. Respect light assumptions, missing probe samples, invalid surfaces, look policy and local overrides. Rechecking fresh inputs clears resolved issues without edits.
4. Export deterministic diagnostics with no personal paths or arbitrary caller text.

## Tests and checks to run
- Unit group ll125_1086 via 1123 on the joined build, Windows and Linux through Hub. Include recovery and privacy cases.
- Fragment check and diff hygiene locally. Hub owns editor and responsiveness stress and full CI.

## Risks and edge cases
Capability alone cannot establish application. Keep independent failures and use opaque references on export. Rebuild on changes and discard stale observations on disconnect.

## Documentation to update
- changelog.d/1086-compatibility-and-repair-report.md with architecture entry.

## Outcome
Implemented the read-only report and export. The independent test engineer supplied six fixtures.
Independent review approved with a request for positive export coverage, now added.
Fragment applicability, partial source inventory, profile and effect label ordering and diff checks passed.
The Hub must run ll125_1086 on the joined sources and verify workspace selection and export with
1083 and 1090. No native run, stress, CI or publication claim.
