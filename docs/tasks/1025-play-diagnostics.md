# 1025: Play diagnostics

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Show current group, actor, target, weight, winning priority, last event and binding status. Provide a scrubbed probe path and event trace.

## Scope

Own Play diagnostics within Authoring. Start inputs from 1008, 1012. Additional acceptance inputs from 1015, 1018, 1019. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/editor/vg124/trace.h
- src/editor/vg124/trace.cpp
- tests/vg124/test_1025.cpp
- docs/tasks/1025-play-diagnostics.md
- changelog.d/1025-play-diagnostics.md

## Acceptance criteria

1. A designer can explain an ignored event, stale member or suppressed profile. Preview and scrubbing never trigger damage, checkpoints or user callbacks.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Authoring acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation and acceptance fixtures

1026 calls capture_trace after Play updates and draw_trace on the Trace page.
Keep bounded event history with group and logical actor IDs, target, step, event, effective
spatial weight, top overlapping weighted priority (numeric ID breaks ties), profile and
dispatch reasons. Distinguish historical events from current diagnostics. Report missing,
disabled and stale inputs. Let the designer set two world points and scrub the segment
as actor, camera or listener. Sample analytic membership using a private query and reducer,
without invoking any action or mutating the live session. Identify native-only limits.

Test empty scenes, missing references, competing overlapping groups, ignored or cancelled
actions, duplicate capture and bounded history, forward and reverse scrub across boundaries
and a bound action counter that remains unchanged. Hub checks joined Play and editor routing.

## Candidate evidence

- `trace.cpp::capture_trace` consumes runtime events, spatial weights and local callback reports after Play updates. The history keeps 256 events with up to 16 reports per event. The panel distinguishes current occupancy and profile catalog status from historical callback outcomes. The history of the discarded Play scene is identified after Stop. Where the gameplay adapter exposes an actor sample, the Trace snapshots cumulative damage, healing and checkpoint totals for that actor across groups.
- `trace.cpp::scrub_probe` samples finite world-space endpoints with a private analytic index and occupancy reducer. The probe uses the runtime targeting, overlap and spatial-weight rules and excludes physics contacts and action dispatch.
- `trace.cpp::native_member_status` checks resolved compound trigger parts and native source revisions. Decoded triggers are cached by owner, collider data and evaluated mesh revision and pruned when the owner leaves the current diagnostics. The panel scales with UI DPI, stacks coordinate fields in narrow docks and shows full truncated labels on hover.
- `test_1025.cpp::run_vg124_1025_tests` contains six cases covering overlapping groups and reversible scrub, missing or disabled members and invalid inputs, cancellation and bounded history, genuine Play outcomes and gameplay isolation, target and layer filtering, and scene changes with empty runtime input. Native and editor execution remain pending the Hub's joined candidate.
