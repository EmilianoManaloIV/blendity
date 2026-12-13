# 0698: Fail the local chain on new widget coverage gaps

- **Status:** in review
- **Authorization:** Standing Hub approval for in-scope performance, HCI and verification follow-ups through the weekly usage reserve.
- **Requirements:** R-14
- **Decisions:** ADR 0166
- **Implementation:** Project implementer for the coverage tool and local chain.
- **PR:** [#529](https://github.com/EmilianoManaloIV/blendity/pull/529) targets main and is carried by [#530](https://github.com/EmilianoManaloIV/blendity/pull/530). Reviewed head `3d96b3feceebf7ff289fbc4dbf01878401fd0e7d`.

## Goal

Restore a usable local release gate while making widget coverage regressions actionable. The exact #528 baseline and flat-normal candidate both fail the extended audit with the same 173 labels lacking a test witness. The required command, action, window and reach checks pass.

## Scope

- In: An exact, reviewable baseline of existing uncovered widget keys, a local chain comparison, standalone strict coverage and focused failure-propagation tests.
- Out (not in this task): Adding app test coverage for every existing key, broadening the widget scanner, changing shipped code, or relaxing other gates.

## Likely files

- `tools/test_coverage_map.py`, its focused self-test, a checked-in widget coverage baseline and `tools/dev/chain.sh`.
- `docs/tasks/0698-widget-coverage-regression.md`, `docs/decisions/0166-widget-coverage-regressions.md`, the decision index, handoff verification instructions and `changelog.d/0698-widget-coverage-regression.md`.

## Acceptance criteria

1. Capture the exact #528 uncovered keys by widget kind and literal label. On that tree, the ordinary and baseline-aware checks pass. The ordinary check still fails when a required route loses coverage and the explicit strict widget check still fails with known gaps.
2. A new uncovered key fails by name, including a same-count replacement. An already-covered key or newly covered widget adds no failure when its stale baseline entry is removed. Stale, duplicate, malformed or missing baseline data fail by name or explanation. The chain never refreshes the baseline itself.
3. Verify that the local chain selects the baseline-aware coverage audit and propagates its failure. Preserve all other audit and product gates. Confirm the exact flat-normal candidate's known widget set matches #528.

## Tests and checks to run

- Run the focused Python self-test, ordinary and baseline-aware checks against the tracked tree, and the strict check as an expected failure. Exercise missing required coverage and new/stale widget keys in scratch.
- Run Bash syntax, changelog and applicable chain audits on the joined tree. Use the sealed matching native and Linux product binaries for the already-finished functional phases because this round changes verification files only. Run the required hosted checks.

## Risks and edge cases

- The map records lexical witnesses to literal labels. It can share a label across controls and does not enumerate all dynamic controls, grids or section headers.
- A tracked baseline can hide growth if rewritten wholesale. Record exact keys, require separate reviewed evidence for any additions, and remove entries when their keys gain coverage or disappear.

## Documentation to update

- Record the check and strict mode in the handoff and the decision in ADR 0166. Add the required changelog fragment.

## Outcome

The exact #528 source reports 398 required routes with zero missing and 173 uncovered widget keys out of 210. Ordinary and baseline-aware checks exit 0. The strict widget check exits 1 as expected and prints the same report. The exact flat-normal source on the same parent passes the baseline-aware check and produces that same inventory. The other local source audits and the fragment check passed on the joined tree.

The independent test engineer passed six Python tests and 19 shell harness scenarios. The coverage stub received the new flags. Its injected exit 32 made the chain fail without changing the baseline, while retaining the rest of the audit sequence. The independent source reviewer approved the tested candidate. The product binaries were verified separately for task 0682. This tooling round changes no product input.
