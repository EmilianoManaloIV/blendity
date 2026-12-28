# 1267: Persist scoped Live Link revisions

- **Status:** in review
- **Authorization:** Hub wiring.json 1267 under the approved 1.2.6 plan
- **Requirements:** 003-005, 020-024
- **Decisions:** ADR 0211 and 0212
- **Implementation:** planning task for cross-cutting integration
- **PR:** Hub integration pending

## Goal
Keep edit previews and exact releases ordered across reconnect and Undo without exposing local branch or project names.

## Scope
- In scope are sender reservations, validated aliases and negotiated editor delivery.
- Receiver advertising, destructive operations, image encoding and Git UI belong to their assigned owners.

## Likely files
- src/editor/livelink{,_window}.cpp, livelink.h and artist126/revisionwire/
- tests/artist126/revisionwire/ and changelog.d/1267-revisionwire.md

## Acceptance criteria
1. Open only with a saved scene marker and verified local project and branch context. Distinguish branches and projects by persistent opaque tokens. Reject detached or unreadable context and damaged established state.
2. Persist increasing object revisions before use across components, reopen and Undo. Reject exhausted counters, stale scopes and competing writers.
3. Resolve mesh owners and unique material channel aliases without sending paths or using map keys as objects. Drop stale bindings on deletion, replacement or scope change.
4. Gate previews and exact releases on current negotiated sessions, keeping legacy snapshots compatible and receiver offers unchanged. A preview cannot retire an outstanding exact release.
5. Avoid opening storage on every idle tick. Stop retires admissions before branch checkout.

## Tests and checks to run
- Focused CPU cases for persistence, branch and alias isolation, stale work and paired envelope encoding. Clang C++17 checks with producer headers, fragment and diff checks.
- No geometry stress section applies to routing. Joined editor builds and live receiver checks are reserved to Hub.

## Risks and edge cases
Ambiguous shared maps, branch switches, missing markers, failed writes, concurrent editors, reconnect and old worker completions.

## Documentation to update
- changelog.d/1267-revisionwire.md and Hub handoff.

## Outcome
The independent tester found a malformed branch suffix. The expanded provider suite
passed 312 checks after correction. Read-only review found a pending texture
replacement issue. The corrected generation and coalescing paths passed isolated
sender probes and independent re-review. Clang C++17 syntax passed with the
producer overlay. Joined builds, image settings integration, live acceptance
and publication remain with Hub. Evidence and candidate commit are recorded in
C:/blab/p126/returns/revisionwire.md.
