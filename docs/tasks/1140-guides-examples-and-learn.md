# 1140: Live Link first sync and bake

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 plan, Hub brief 1140 and joined lesson assignment j1140 on 48a814e1
- **Requirements:** R-01 window navigation, R-06 scene transfer, R-07 Learn and console access, Q-03 checks, Q-04 and Q-06 responsive cancellation, Q-05 undo boundaries
- **Decisions:** ADR 0055, 0086, 0178, 0183, 0123
- **Implementation:** documentation and CPU examples on 439a18a3
- **PR:** Hub integration

## Goal
Guide a first-time user through syncing a room, choosing a lighting route and checking the result in each destination.

## Scope
- In: existing Learn actions and lesson text in src/editor/lessons.cpp, manual presets, generated file locations, safe retry and downgrade.
- Out: renderer changes, installers and live qualification.

## Likely files
- docs/guides/live-link-125.md, docs/LIVELINK.md, four bridges/*/README.md files and tools/ll125/guides/

## Acceptance criteria
1. Each receiver links to a timed exercise with native, imported and preview distinctions and artifact locations.
2. Provide reproducible settings, a rejected update and recovery preserving local edits and old peers, plus downgrade steps.
3. Explain how to inspect matched captures, missing evidence and offline persistence.

4. Trace joined commands and panel data sources. Teach working actions, missing evidence and fallbacks in Learn and guides. Verify lesson syntax and guide consistency on CPU.

## Tests and checks to run
Check links and example consistency, reject a broken copy and verify a restored copy. Run changelog validation. Hub verifies joined labels and live results with 1083, 1131–1134 and 1138. No runtime or geometry changes requiring isolated stress.

## Risks and edge cases
Unsupported profiles, stale pages, duplicate lighting and unverified new controls can mislead a beginner.

## Documentation to update
Guide, protocol and bridge entry points, changelog.d/1140-guides-examples-and-learn.md.

## Outcome
Independent CPU test on the 439a18a3 working copy confirmed ten links, eleven unique profiles, missing-row rejection and restoration. Corrected lesson and Lighting labels from the test report. Run py tools/ll125/guides/check.py and py tools/dev/changelog.py check. Final review evidence goes to the Hub return. Joined editor, capture and offline checks remain pending.

Joined source check on 48a814e1 traced Learn commands through learn.cpp and livelink_window.cpp. The monitor has no session provider, selection supports Reveal, and comparison status is distinct from image acquisition. Independent CPU testing covered the lesson syntax and guide. Full changelog validation is blocked by the unrelated 1096 fragment. See the j1140 Hub return for final evidence.
