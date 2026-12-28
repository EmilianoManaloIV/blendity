# 1388: Godot Mixed and Freight transport evidence

- **Status:** in review
- **Authorization:** Hub assignment for approved 1.2.5 #555 at 83b11b1ad
- **Requirements:** Q-03
- **Decisions:** ADR 0055 unchanged
- **Implementation:** godot1384-fix
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)

## Goal
Supply the missing tick-one Godot handshake for both supplemental baselines.

## Scope
Disposable Godot probes and focused CPU tests only. Preserve standalone
baselines, receiver behavior, sealed stages and shared journal checks.

## Likely files
tools/ll125/volumes/probes/glive.gd, godot_volume.gd and
tools/ll125/volumes/test_godot_volume.py.

## Acceptance criteria
1. Preserve the sent hello and connected port for Mixed and Freight.
2. Write a tick-one session before acknowledgment with observed sync end
   and normalized VG1 capability. Retain the offer and port in raw evidence.
3. Keep non-opt-in runs free of supplemental files. Fail on missing proof.

## Tests and checks to run
Focused CPU checks, independent test then review, changelog and diff checks.
Hub owns fresh native captures. No geometry or stress changes.

## Risks and edge cases
A reconstructed hello, incomplete attachment or stale port cannot certify sync.

## Documentation to update
changelog.d/1388-godot-transport.md and Hub handoff.

## Outcome
Run py -3 -B tools/ll125/volumes/test_godot_volume.py for CPU controls.
After fresh supplemental baseline normalization, repeat with --baselines RUN
to check both godot/sessions.jsonl journals against port.txt, godot/1.hello
and godot/1.raw.json. Native evidence remains pending.
