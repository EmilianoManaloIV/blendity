# 1134: Return edit and recovery acceptance

- **Status:** approved for dispatch
- **Authorization:** owner approved 1.2.5 plan, Hub brief 1134
- **Requirements:** Q-03, Q-05. R-01, R-06 and R-07 cover editor, interchange and access regression boundaries. Q-04 and Q-06 remain joined responsiveness checks.
- **Decisions:** ADR 0055 (preserve legacy imports), 0123, 0134
- **Implementation:** verification worker
- **PR:** Hub integration

## Goal
Detect stale overwrites, partial commits and feedback across four Live Link destinations.

## Scope
- In: offline proposal fixtures and validation of observed joined session traces.
- Out: implementing transport, persistence or editor behavior.

## Likely files
- tools/ll125/conflicts/ Python checker, tests and operator instructions

## Acceptance criteria
1. Alternate source and destination edits, race two peers on one base, reject stale changes and preserve independent fields.
2. A two-object commit takes one Undo. Losing an acknowledgement and restarting cannot duplicate writes.
3. Decline, missing parent, keyed or locked property, local override and unsupported or legacy edits preserve both projects and unrelated data. No echoes.

## Tests and checks to run
Exercise good and corrupted traces with Python unittest. Check fragments. Hub runs joined editor and Live Link groups, responsiveness stress and live captures on isolated copies.

## Risks and edge cases
Synthetic traces cannot establish editor behavior. Compare managed values separately from monotonic revisions and record local destination state before each decision.

## Documentation to update
changelog.d/1134-return-edit-and-recovery-acceptance.md and operator instructions.

## Outcome
Five Python tests passed independently and on rerun. Independent review approved the offline checker and requested clarification of the crash target, now specified as Blendity. CLI probes accepted synthetic observations and rejected incomplete and mutated destination forms for all four peers. Fragment validation passed. Joined editor, durable restart and CI results remain with Hub.

## Joined integration on 48a814e1
Hub authorized automation under tools/ll125/conflicts for the actual sender
and receiver. Use an explicit isolated loopback port and scene, negotiate
two peers, derive edits from live transform grants, check wrong-session,
competing bases, duplicate delivery, partial-line abort and fresh reconnect.
Require wire evidence of accepted state and unchanged revision after refusal.
Exercise the real Blender return adapter with isolated CPU doubles and test
framing and failure paths without builds. Hub retains editor and build gates.

Seven CPU tests passed including loopback delivery through Blender Stream and
snapshot.receive, cached and silent duplicates and eight sender fault cases.
Independent review approved after a duplicate receipt validation fix.
Live sender and editor gates remain pending. Joined fragment validation
stopped at the unrelated README directive in the 1096 fragment.
