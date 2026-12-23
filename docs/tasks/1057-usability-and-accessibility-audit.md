# 1057: Usability and accessibility audit

- **Status:** approved
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Test discovery, keyboard flow, high DPI, contrast, narrow panels, focus and large selection navigation. Route fixes to the owning task.

## Scope

Own Usability and accessibility audit within Quality and delivery. Start inputs from 1009. Additional acceptance inputs from 1026, 1052. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- tests/vg124/accessibility/
- tools/vg124/accessibility.py
- tests/vg124/test_1057.cpp
- docs/tasks/1057-usability-and-accessibility-audit.md
- changelog.d/1057-usability-and-accessibility-audit.md

## Acceptance criteria

1. Complete a full baked-room grouping and repair workflow with keyboard only and without color cues. Verify no destructive default or hidden failed row.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Quality and delivery acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Audit design

Generate legacy text meshes from the 1009 stripped and edited mansion solids,
and exercise the stress member list from the same manifest. Check 1052 discovery,
1026 focus, keyboard-only grouping A/C/D, Undo and Redo, edited A/B/C warnings,
cancel, deliberate restoration and retry at normal and narrow high-DPI sizes.
Require text cues, safe defaults and measured contrast in each editor theme.
Bind manual observations to candidate and fixture hashes. Exercise malformed,
missing and contradictory reports independently with Python unittest.
The Hub runs joined UI checks and routes failures before release. Independent
test and review roles check this harness before handoff.
