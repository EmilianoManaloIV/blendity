# 1401: Godot clean disconnect before volume reconnect

- **Status:** in review
- **Authorization:** Hub assignment for approved 1.2.5 #555 at 413118561
- **Requirements:** Q-03
- **Decisions:** ADR 0055 unchanged
- **Implementation:** godot1401
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)

## Goal
Let the disposable receiver acknowledge a clean sender FIN after controls
tick six or wall tick one without reading a closed socket.

## Scope
Inspect related poll sites. Limit changes to disposable volume probes,
focused CPU regression checks and round records. Preserve the baseline,
sender, production bridge, sealed stage and qualification gates.

## Likely files
tools/ll125/volumes/probes/godot_volume.gd and
tools/ll125/volumes/test_godot_volume.py.

## Acceptance criteria
1. Require a connected socket going into the disconnect wait. Inspect
   status again after polling before querying available bytes.
2. Only a successful poll ending in STATUS_NONE can admit the close marker.
   Reject errors, trailing bytes, invalid byte counts and timeout.
3. Preserve framing, token and fresh generation checks.

## Tests and checks to run
CPU regression and existing Godot controls, independent test then review,
fragment and diff checks. No geometry changes or stress runs.

## Risks and edge cases
Godot can close the socket during poll. A failed poll or unexpected state
must never be credited as an orderly disconnect.

## Documentation to update
changelog.d/1401-godot-disconnect.md and Hub handoff.

## Outcome
Both new source controls failed before the fix. All ten checks in
tools/ll125/volumes/test_godot_volume.py passed after it. The read-only
--baselines check passed on n83fix/v/run. Baseline glive.gd already checks
status after polling and before reading. The Hub still needs to observe
fresh controls and wall reconnects on the joined revision.
