# 1346: Document joined qualification evidence

- **Status:** in review
- **Authorization:** Hub dispatch for owner-approved 1.2.5 [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)
- **Requirements:** Q-03, Q-05, tasks 1141 and 1342 through 1345
- **Decisions:** ADR 0123 and 0134
- **Implementation:** doc1346 on 20cd75fa61ac1bfab7dfbd590a4106f4ed15e595

## Goal
Give the Hub reproducible commands and the evidence layout required by the joined checker.

## Scope
Documentation only. No checker changes, native runs, capture changes or qualification claims.

## Likely files
tools/ll125/qualification/README.md and changelog.d/1346-qualification-guide.md.

## Acceptance criteria
1. Match CLI arguments, report paths, digest and independent review requirements to the joined sources.
2. Explain bake refusals, gallery replay and exceptions, URP diagnostics and native relay observations.
3. Distinguish offline verification from real joined evidence and release authorization.

## Tests and checks to run
Check CLI help and template, focused Python qualification and visual tests, independent test then review, fragment and diff checks.

## Risks and edge cases
Moving or rewriting files can break evidence references. Older captures and diagnostics cannot qualify a new build.

## Documentation to update
Qualification guide and matching fragment. Hub retains joined verification.

## Outcome
On the joined base, Python 3.14.6 passed 31 qualification, 16 bake and
41 visual CPU tests. Checked six CLI help screens, template generation
(365 rows), missing revision (exit 2) and blank candidate (blocked, exit 1).
All 194 fragments passed. Independent testing caught stage numbering and
single-trace limits, now documented. No native or release credit.
