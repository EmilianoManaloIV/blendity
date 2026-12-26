# 1230: Mixed selections

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 075 belongs to components.
- **Requirements:** R-01, R-03, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** components worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

List compatible and incompatible targets with reasons. Require confirmation before changes and support cancellation and single-step Undo.

## Scope

Plan 075 covers mixed selections. Coordinate with 073 Component rules, 074 Inspector picker. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/components`, `src/editor/blockout_editor.cpp`, `tests/artist126/components`, `stress/artist126/components`, `tools/artist126/components_checks`. Use only the relevant subset.

## Acceptance criteria

1. List compatible and incompatible targets with reasons. Require confirmation before changes and support cancellation and single-step Undo.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Exercise a mixed selection of eligible, locked and incompatible objects. Verify preview, stale selection rejection, cancel and a single undo boundary for compatible additions. Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1230-mixed-selections.md with the relevant guide changes under ADR 0123.

## Outcome

The review module keeps the scene serial, revision, selected object IDs in order, source modifier slot and
type, and the displayed compatibility results. At confirmation it recomputes eligibility and checks
that the displayed results still apply. The Editor owns the Undo boundary and Auto Colliders setup.

The fixture in tests/artist126/components/a126_components_review_tests.cpp covers mixed reasons, cancellation,
stale scene/revision/order/eligibility, duplicates, locked targets and preservation of copied modifier
settings. The source and fixture passed Windows Clang C++17 syntax checks. Joined Editor execution,
single-step Undo evidence, Linux coverage and independent review remain with the workstream and Hub.
