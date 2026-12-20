# 0192: Action owners explain availability across editor surfaces

- **Status:** accepted through the approved 0848 plan
- **Date:** 2026-12-20
- **Requirements:** R-01, R-07, U-03

## Context
An artist may discover Unwrap in search before selecting a mesh. Hiding it prevents discovery. Separate menu and search predicates can disagree after a selection, mode, job or permission change. ADR 0060 calls for discovery from multiple editor surfaces.

## Decision
The action owner supplies a read-only availability query. Evaluate the relevant live selection, mode, running work and permissions for that action. An unavailable result gives a specific reason, a safe next step and optionally a Learn lesson. Querying must never change selection, modes, jobs, permissions, scene data or Undo.

Menus, command search and controls use the same result for the same action. Keep unavailable matches discoverable, expose the reason and next step to keyboard and pointer users, and preserve the command identity and its shortcut. Refresh the result when drawing. Check again immediately before dispatch, including keyboard activation. Refusal leaves edits and execution history untouched. Authoritative validation still runs at the point of mutation, including on workers.

## Consequences
Action owners can change a prerequisite once. A displayed result can become stale, so callers cannot cache permission to execute. Keep checks inexpensive and limit them to relevant visible actions. Adoption is incremental. Task 0846 supplies the first owner contract and task 0848 consumes it for Unwrap. Test unavailable and available states, transitions before dispatch and the absence of side effects on refusal.
