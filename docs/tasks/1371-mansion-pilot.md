# 1371: Disposable Mansion capture pilot

- **Status:** in review
- **Authorization:** 1.2.5 Hub pilot1371 assignment at 214db0f36
- **Requirements:** R-05, R-06, R-11, Q-03, Q-05
- **Decisions:** ADR 0183, 0123. Shared diagnostic contract 1365.
- **Implementation:** pilot1371, independent test then review
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555) via Hub

## Goal
Exercise a frozen mono Mansion pair through one actual sender and Unity URP connection.

## Scope
Disposable local diagnostics only. No public transport, product changes, replay substitution, lock claims or edits to archived captures.

## Likely files
tools/ll125/visual/pilot/ and changelog.d/1371-mansion-pilot.md.

## Acceptance criteria
1. Stage a fresh scratch Unity project, joined bridge, 1125 card, gallery camera and lamp. Require the calibrated control before connecting.
2. Bake once and drive 1366 and 1367 through 0 then 66 with the west wall edit on the same connection. Reject missing readiness, peer failure, timeout, abort or invalid paired receipts and image hashes.
3. Preserve logs and native evidence. Explain joined run, retry, slot and remaining qualification gates.

## Tests and checks to run
Focused CPU staging, archived card read-only, ordering, abort and tamper tests. Independent tests then review, fragment and diff checks. Hub owns builds, editor/GPU slots and joined checks.

## Risks and edge cases
Stale discovery, Unity automatic connection, early disconnect on final ACK and inherited preferences could invalidate a run.

## Documentation to update
Pilot README and round fragment.

## Outcome
Staged the 1125 card, camera and lamp with a live supervisor. Eight CPU tests passed via py -3 -B tools/ll125/visual/pilot/test_pilot.py. Reproduced the archived 1132 pin0 scene byte for byte and the card observations exactly. Independent CPU testing compared 89 package files and simulated both completion and six failures. Joined builds, native captures, repeat, abort, recovery and qualification remain Hub gates.
