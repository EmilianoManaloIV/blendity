# 1302: Draw Piece placement on Windows

- **Status:** reviewed, pending Hub integration
- **Authorization:** Owner-approved 1.2.6 plan 085, Hub assignment fixplacement in wiring.json
- **Requirements:** R-01, R-02, R-07, Q-03 through Q-06
- **Decisions:** Existing ADR 0223
- **Implementation:** fixplacement with independent test and review
- **PR:** Hub integration pending

## Goal
Restore the selected placement mode and off-grid drawing on Windows. Win4 failed nine checks when valid project settings did not persist.

## Scope
Keep the viewport indicator synchronized with the committed project choice on the activation frame. Exercise the production store and actual drawing events. Round 1299 owns shared settings validation. Preserve saved data, snapping algorithms and other editor wiring.

## Likely files
- src/editor/blockout_tool.cpp
- tests/artist126/placement/a126_placement_tests.cpp

## Acceptance criteria
1. Each viewport selection shows the committed mode by mouse release without starting a footprint. Reopening two projects restores independent modes. Invalid input preserves the choice.
2. All three keys survive project store validation and serialization. A failed save leaves the previous choice and external data intact.
3. Preserve the original off-grid Free, Editor and Ctrl checks, Blockout grid width and Escape cancellation. No new per-frame file access.

## Tests and checks to run
Run focused CPU checks with the baseline and corrected settings where available. Hub runs the joined a126_placement and editor groups across builds and platforms. No geometry algorithm or stress section changes.

## Risks and edge cases
Check both button directions, stale settings and the default for unknown keys. Keep the store as the sole authority.

## Documentation to update
Add changelog.d/1302-draw-piece-placement.md under ADR 0123.

## Outcome
Independent testing added release-frame, reopen, explicit override and stale-save checks. Independent review approved. The button background can lag the underline by one frame because buttons paint before activation returns. MSVC compiled the tool and test. All 20 snap checks passed. Optimized validation rejected all three keys before round 1299 and accepted all three with its store. Disk save, stale rejection and reload passed for each key. Hub must join 1299 and rerun the placement and editor groups. See the fixplacement handoff for the candidate SHA and evidence.
