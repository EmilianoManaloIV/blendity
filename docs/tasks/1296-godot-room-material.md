# 1296: Diagnose the Godot Office Ceiling material mismatch

- **Status:** in review
- **Authorization:** Hub assignment under the owner-approved 1.2.6 room acceptance work
- **Requirements:** R-04, R-06, R-11, Q-03 through Q-06
- **Decisions:** ADR 0055, ADR 0215
- **Implementation:** syncgodot follow-up with independent review
- **PR:** Hub integration pending

## Goal
Identify why the Windows win4 Godot room run failed the active-material check and correct the responsible receiver behavior if necessary.

## Scope
Read the captured room evidence, probe and sender. Limit product changes to Godot. Route probe and sender issues to Hub. Keep acceptance checks unchanged.

## Likely files
- bridges/godot/addons/blendity_livelink material handlers and dedicated receiver tests if needed
- changelog.d/1296-godot-room-material.md

## Acceptance criteria
1. Trace the failing comparison to concrete observed data and identify any other inconsistent stages.
2. Preserve the intended source material, texture assignment and artist overrides through updates and reconnect.
3. Add focused regression coverage for any receiver change. Supply exact Hub corrections for problems outside Godot.

## Tests and checks to run
Replay offline checks on recorded inputs, check diffs and changelog, obtain independent review. Hub owns engine runs and builds.

## Risks and edge cases
Generated shader names, duplicate material names, fallback assignment, stale texture keys, and probe assumptions across revisions.

## Documentation to update
Record findings and checks in the fragment and handoff.

## Outcome
The original capture failed the active-name comparison on the first surface. All 32 names match the external material file stems that Blendity assigns in src/scene/scene_io.cpp, load_material_asset_at. None match the embedded fixture names. Fixture alignment belongs to Hub round 1298. No change to naming rules or probe checks.

The reconnect capture also has an empty binding. The sender can announce the session after snapshot delivery. The probe needs to wait for a complete binding before starting its quiet-frame count. The Hub received this correction. The original run cannot establish session continuity.

Independent diagnostic comparisons found 96 matching map fields and nine matching geometry groups using file stems and the intentional initial ceiling omission. All UV2 channels were absent. The two missing-surface warnings lack owner and slot details. The sender enumerates all renderer slots, including unused slots. A separate receiver defect treated source slot numbers as dense native indices. The receiver now uses the GLB slot mapping for updates and tracks revisions by source slot.

The independent tester added bridges/godot/material_slot1296_test.gd. The reviewer approved tree d417e80b. The unchanged 1283 offline controls passed 10/10. Lexical grouping, preloads, whitespace and changelog checks passed. Hub must run Godot replay and a new witnessed room trial.
