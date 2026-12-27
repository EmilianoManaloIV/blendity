# 1437: Validate lighting timing and bake guidance

- **Status:** in review
- **Authorization:** Hub assigned 1437 under the approved 1.2.6 lighting acceptance work.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** ADR 0123 for the changelog fragment. No protocol change.
- **Implementation:** Dedicated lightcheck1437 worktree. Independent testing and review.
- **PR:** Hub integration pending

## Goal

Correct the two discrepancies between task 1247 and the lighting queue and policy found during the e9ae audit.

## Scope

Change only the offline validator, its capture guidance and focused tests. Read the actual queue, policy and display paths. No receiver, editor, Blender or capture edits.

## Likely files

tools/artist126/lightcheck/check.py and README.md, tests/artist126/lightcheck/, changelog.d/1437-lighting-validation.md.

## Acceptance criteria

1. Fully Automatic updates cheap edits immediately, queues expensive work during editing, rebuilds after release and handles full work automatically. Reject premature work. Retain Smart and Manual behavior.
2. Match resolve for all policies and support combinations, including per-object overrides. Distinguish native-only local bake guidance with no automatic work from rebuild, native-only source guidance from metadata-only unsupported, and preserve package precedence.
3. Document normalized guidance using actual source evidence, with raw display evidence required for live review. Never credit an unperformed bake. Keep fallback validation and synthetic safeguards.
4. Regression-test the old failures and compare expectations to production C++ policy and timing in a focused CPU check. Retain all 234 cases.

## Tests and checks to run

Run py -3 -B -m unittest discover -s tests/artist126/lightcheck, focused production policy and timing parity, CLI matrix, changelog and staged whitespace checks.

## Risks and edge cases

Receiver wording varies. Avoid presenting normalized statuses as observed UI. Unsupported routes require demonstrated fallback.

## Documentation to update

Update the capture guide and task fragment.

## Outcome

The validator now follows `BakeQueue::next` and `resolve` in
`src/editor/artist126/lighting/a126_lighting_{timing,policy}.cpp`.
The guide distinguishes normalized policy results from raw receiver messages.
`Editor::poll_linked_bake` in `src/editor/livelink_window.cpp` submits
full-scene work. Live evidence for the other cost classes remains open.

All 23 CLI tests passed. The standalone parity check matched 384 policy decisions and three queue traces. Hub integration pending.
