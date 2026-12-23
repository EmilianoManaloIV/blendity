# 1022: Volume Groups browser

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Build a searchable list with group colors, purpose, member counts, per-floor filters, solo, visibility, enabled state and missing members.

## Scope

Own Volume Groups browser within Authoring. Start inputs from 1008. Additional acceptance inputs from 1021. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/editor/vg124/browser.h
- src/editor/vg124/browser.cpp
- tests/vg124/test_1022.cpp
- docs/tasks/1022-volume-groups-browser.md
- changelog.d/1022-volume-groups-browser.md

## Acceptance criteria

1. Find a zone by label or owner. Isolate one of several groups on the same object. Large lists scroll without processing every row each frame.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Authoring acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation and verification

Use editor-local solo and hidden IDs, shared overlay world Y slice in metres (inclusive member bounds), and the ordered profile purposes. A click on a group opens its Inspector. Enabled edits require editable mode and an unlocked, unique ID and create one Undo entry. Search folds ASCII case across group, member and owner names and decimal IDs. Cache by scene serial, edit and model revision. Refilter on search or slice changes and clip the scroll range before drawing.

Test empty models, missing and duplicate references, two groups sharing an owner at different elevations, independent solo and hide, locked enabled changes, purpose lookup and bounded work on repeat scrolling. Independent test-engineer and code-reviewer checks precede handoff. Joined UI events and Undo verification belong to Hub.
