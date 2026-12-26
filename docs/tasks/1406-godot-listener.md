# 1406: Observe Freight sync and trigger windows in Godot

- **Status:** in review
- **Authorization:** Hub assignment for approved 1.2.5 #555 on 5195e8156
- **Requirements:** Q-03
- **Decisions:** ADR 0055 unchanged
- **Implementation:** godot1406
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)

## Goal
Cover Freight before the first apply, then distinguish actual tagged
callbacks from the untagged crossings. In physicalfcf7 tick one had no
runtime listener. Tick two already had callbacks during the baseline visits.

## Scope
Only disposable Godot instrumentation and CPU controls. No production
changes, generated outcomes, sealed stage changes or changes to 1401.

## Likely files
tools/ll125/volumes/probes/glive.gd, godot_volume.gd and
tools/ll125/volumes/test_godot_volume.py.

## Acceptance criteria
1. Install real Freight runtime listeners before sync without adding groups,
   sensors or effects. Track identity and verify connections across windows.
2. Require real tagged Enter and Exit callbacks before trusting untagged
   silence. Keep stays, cancellations, duplicate events and window bounds.
3. Identify controls trigger crossings and retain actual events through
   disable, reconnect and restoration. Fail closed on listener or control loss.
4. Preserve baseline results, transport framing and disconnect checks.

## Tests and checks to run
CPU controls including negative cases, independent test then review, fragment
and diff checks. Hub owns fresh captures. No geometry or stress changes.

## Risks and edge cases
A late or replaced listener cannot prove sync silence. A disconnected
trigger or missing control cannot prove a quiet negative crossing.

## Documentation to update
changelog.d/1406-godot-listener.md and Hub evidence handoff.

## Outcome
Run py -3 -B tools/ll125/volumes/test_godot_volume.py for CPU checks.
Repeat with --windows RUN after fresh normalized Freight and complete
controls. The earlier n83fix archive fails with unobserved sync as expected.
The real project runtime is mounted by this probe before the connection.
This tests signal delivery on that component. It cannot establish automatic
creation in a production scene or authored effect execution. Confirm the
new trial independently with the original transport and journal gates.
