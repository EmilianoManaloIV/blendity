# 1069: Return edit and conflict contract

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 plan, Hub brief 1069 at 439a18a3
- **Requirements:** Q-03 through Q-06, R-05 and R-11 for lighting-related fields. R-06 import and R-10 filters remain unchanged.
- **Decisions:** ADR 0217 extends ADR 0055
- **Implementation:** cross-cutting contract owner
- **PR:** Hub integration pending

## Goal
Allow a project to accept a remote field change without losing concurrent work or sending edits back in a loop.

## Scope
Define versioned logical messages and a pure CPU decision function. Transport, value decoding, project persistence, UI and actual scene Undo belong to adapters and 1082.

## Likely files
- src/scene/ll125/ll125_edits.h and .cpp
- tests/ll125/test_1069.cpp

## Acceptance criteria
1. Require negotiated opt-in, matching project and origin, managed field and per-field authority. Default to manual snapshot. Protect overrides. Require explicit review for proposal-only edits.
2. Two proposals against the same field revision conflict after the first commit. Allow a disjoint edit from the same baseline. Reject invalid batches without partial changes.
3. Produce one reversible transaction for accepted differences. Refuse stale reviews, allow cancellation and skip unchanged values.
4. Acknowledgements and replays after reconnect generate zero writes. Suppress echoes to the originating peer.

## Tests and checks to run
Independent CPU fixtures for criteria 1–4. Hub runs 1069, Live Link and editor on Windows and Linux plus CI and joined responsiveness checks. No geometry changes.

## Risks and edge cases
Do not reuse revisions on undo, substitute display names for identities or accept a remote claim of local trust. Bound work to the proposed fields.

## Documentation to update
ADR 0217 and changelog.d/1069-return-edit-and-conflict-contract.md with architecture section.

## Outcome
Implemented the logical contract in ll125_edits.h and evaluate_edit in ll125_edits.cpp.
A Python JSON check compared the two ADR examples with the Hub sample, correlated project,
origin and sequence, checked the ten transform components and confirmed base 7 to revision 8.
The two lines joined by LF without trailing LF have SHA-256
a477d32cd6c11c21f095f31aabcc6b8e5a1dd737bdc805a9b66cb397a692e816.
The fragment applied once with py tools/dev/changelog.py check. Independent tests use
blendity_tests --group ll125_1069. Native execution, editor Undo, persistence across restart,
mixed peers, CI and published head await Hub verification. No installation or publication here.
