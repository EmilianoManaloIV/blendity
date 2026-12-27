# 1427: Preserve Godot AC2 when withholding VG1

- **Status:** in review
- **Authorization:** Hub assignment for approved 1.2.5 #555 at 6692e2cc2
- **Requirements:** Q-03
- **Decisions:** ADR 0055 unchanged
- **Implementation:** legacy1427
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)

## Goal
Identify why legacy owner 20 received a removal and restore the independent
trigger capability without claiming silence from a missing collider.

## Scope
Only disposable Godot instrumentation, CPU controls and round records.
Keep the same sites fixture, production parsers, receivers, disabled
semantics, callback accounting and sealed captures.

## Likely files
tools/ll125/volumes/probes/godot_volume.gd and test_godot_volume.py.

## Acceptance criteria
1. Remove VG1 only. Preserve the original AC2 integer tokens and features.
2. Reject a malformed offer, missing or disabled trigger, VG1 delivery,
   failed physical crossing or unexpected callbacks. No synthetic events.
3. Trace the retained wire and compare it with controls. Record the
   downstream #556 implications and fresh verification requirements.

## Tests and checks to run
CPU regression and read-only replay, independent review, fragment and
diff checks. Hub owns native trials. No geometry or stress changes.

## Risks and edge cases
Godot JSON parsing represents numbers as floats. Re-encoding the whole
offer can invalidate integer-only tokens. A valid hello alone cannot
prove delivery, applied shape or crossing.

## Documentation to update
changelog.d/1427-godot-ac2.md and Hub handoff.

## Outcome
The archived d3d9 legacy hello used floating tokens for versions and limits.
wire.cpp tokens rejects them before wire_caps negotiates AC2. With the same
sites fixture the controls wire delivered a trigger set. Legacy delivered
only a removal before receiver apply. Preserve the compact sorted hello
and fail closed if its VG1 suffix changes.

Run py -3 -B tools/ll125/volumes/test_godot_volume.py for CPU checks.
Repeat with --silence RUN on fresh joined output to compare the actual
hellos and verify AC2 delivery, applied shape, overlap and action accounting.
Carry this probe and test together to #556. No native result yet.
