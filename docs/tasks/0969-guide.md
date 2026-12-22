# 0969: Auto Colliders first walkthrough

- **Status:** in review
- **Authorization:** Owner approved all 39 Auto Colliders 1.2.3 tasks on 2026-12-21. Hub dispatched row 0969.
- **Requirements:** R-09, R-08
- **Decisions:** ADR 0196. No new decision needed.
- **Implementation:** Assigned guidance worker
- **PR:** Hub integration pending

## Goal
A first-time user can fit static collision, diagnose a blocked route and check what reached an engine.

## Scope
- In scope are Learn text, a reproducible building, prop and stair walkthrough, warnings and a capability matrix.
- Outside scope are editor behavior, registration, receiver changes and certification.

## Likely files
- docs/guides/auto-colliders.md
- src/editor/lessons.cpp
- docs/tasks/0969-guide.md
- changelog.d/0969-guide.md

## Acceptance criteria
1. A first-time tester can prepare each example, preview, inspect, apply, undo and check the saved result using only the instructions.
2. A reader can identify a blocked opening, stale fit or budget refusal and recover without losing manual work.
3. Explain advanced versus basic controls, geometric versus Play evidence, export limits and each Live Link receiver including unknown delivery.
4. Preserve existing lesson parsing and commands. No editor regressions.

## Tests and checks to run
- Independent first read and static lesson and fragment checks locally. Compare labels to 0956, 0959 and 0960.
- Hub runs Learn and editor tests, editor stress and first-use replay on the joined build. Record revision, examples, warnings, observed routes and receiver versions. Leave unavailable checks open.

## Risks and edge cases
A legacy single collider competes with the fit. Changing a mesh can invalidate a preview. Receiver negotiation, file export and actual physics have different limits.

## Documentation to update
Guide, existing Learn lesson and changelog fragment with README link per ADR 0123.

## Outcome
Added the guide and expanded Keep a doorway open in Learn. Independent first-time source walkthrough traced the three setups, preview and recovery paths, file checks and receiver scope. Separated scene budget from object limits after that check. All 553 Try-it lines were preserved. Fragment check passed across 92 entries. Producer snapshots and review evidence are in the Hub return for 0969.

First-time interactive reproduction, joined Learn and editor checks, stress, physics, exports and receivers remain open for the Hub. No runtime results are claimed.
