# 1414: Observe Godot wall and legacy sync without volume groups

- **Status:** in review
- **Authorization:** Hub assignment for approved 1.2.5 #555 on 925895597
- **Requirements:** Q-03
- **Decisions:** ADR 0055 unchanged
- **Implementation:** godot1414
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)

## Goal
Measure wall load and reconnect and legacy load with a real listener
present before sync. The earlier probe relied on group delivery to create it.

## Scope
Disposable Godot probe and CPU checks only. Preserve transport, shared
gates, original baselines and archived stages. Never inject VG1 or groups.

## Likely files
tools/ll125/volumes/probes/godot_volume.gd and test_godot_volume.py.

## Acceptance criteria
1. Mount the existing runtime before connecting for wall and legacy.
   Record identity and verify live subscriptions before and after apply.
2. Retain all signals. Reject unexpected groups, missing or replaced
   listeners and any callback in the quiet windows.
3. Exercise actual legacy collision with a bound local action and compare
   against controls. Never infer quiet actions from absent bindings.
4. Verify the saved runtime and existing wall inventory on offline reopen
   without attaching a replacement or connecting.

## Tests and checks to run
Focused CPU tests with rejection cases, independent test then review,
changelog and diff checks. Hub owns fresh native runs. No geometry edits.

## Risks and edge cases
Separate native runtime, physics and action evidence. Early instrumentation
must not grant credit for production creation, unrelated signals or missing
traffic. A failed control invalidates silence.

## Documentation to update
changelog.d/1414-godot-silence.md and Hub evidence.

## Outcome
Run py -3 -B tools/ll125/volumes/test_godot_volume.py for CPU controls.
After fresh joined captures repeat with --silence RUN to check the Freight
and controls positives, legacy overlap and alarm, wall subscriptions, saved
component and wall inventory. Keep shared journal checks. A probe-owned
alarm toggles a local node on real group 200 signals. This measures that
binding only. Native delivery, persistence and release evidence remain open.
