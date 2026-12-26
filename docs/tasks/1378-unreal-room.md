# 1378: Concurrent Unreal room observations

- **Status:** approved for dispatch
- **Authorization:** Hub 1374–1378 assignment under the approved 1.2.6 receiver matrix, plan 097
- **Requirements:** Office Ceiling, deletion, selective reconnect and saved scene fidelity
- **Decisions:** ADR 0055. No new architecture.
- **Implementation:** Unreal lane worker on 80e27e631
- **PR:** Hub integration

## Goal
Observe the shared room through the UE 5.8 editor, including a saved level reopened offline and an independent clean import.

## Scope
Reuse the disposable P4 probe. No changes to product, build registration, sender or other receivers.

## Likely files
Only tools/artist126/hub/four/unreal1378, tests/artist126/unreal1378, this spec and changelog.d/1378-unreal-room.md.

## Acceptance criteria
1. Stage fresh disposable Lobby projects. Require UE 5.8, isolated preferences for offline use and atomic readiness after editor bootstrap.
2. Follow four1374 run and phase barriers. Observe one sender, explicit loopback connection, ceiling change, selective reconnect and staircase deletion. Reject stale, absent or inconsistent observations.
3. Check native owners, attachments, camera helpers, environment lifecycle, mesh sections, positions, UVs and texture pixels against the P4 fixture and compare deleted with clean.
4. Bake and save the persistent map, validate Content files and recheck native bindings and actors in a fresh disconnected editor.
5. Document watchdogs, launch and evidence limits. Hub owns external process timing, slow relay, simultaneous editors and runtime authorization.

## Tests and checks to run
Run isolated Python staging and mutation tests and fragment validation. No app builds, stress, engine launches or GPU work in this round. A later Hub trial must verify the native stages and editor responsiveness at barriers.

## Risks and edge cases
Startup world changes, stale requests, reconnect replacing owners, preview leaks and late saves must fail closed.

## Documentation to update
Lane README and round fragment.

## Outcome
Independent synthetic testing and read-only review completed. Three lane tests, 38 P4 Unreal tests, 18 room tests and changelog validation passed. Native compilation, the coordinated trial and rendered checks remain with Hub.
