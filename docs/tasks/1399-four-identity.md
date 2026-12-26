# 1399: Persistent scene identity for concurrent Unreal saves

- **Status:** approved for dispatch
- **Authorization:** Hub 1399, approved 1.2.6 room trial
- **Requirements:** durable Unreal scene bake from the shared disposable sender
- **Decisions:** existing Live Link identity contract, no new architecture
- **Implementation:** ue1399 at 8e30c9234
- **PR:** Hub integration

## Goal
Correct the sender setup that caused run-b to exit after deletion. Room-live.log line 1990 records the preview-only source rejection at BakeScene. The staged sender never requested persistent identity.

## Scope
Only the disposable four-editor harness. Preserve CanWrite, bake and cold verification and all existing relay and timing assertions.

## Likely files
tools/artist126/hub/four/four1374/{sender.cpp,room.py,peer.py,README.md}, tests/artist126/four1374, this spec and changelog.d/1399-four-identity.md.

## Acceptance criteria
1. Enable identity on the fresh sender copy after opening the scene and before Live Link starts. Reject stale, missing, linked or malformed markers before editor launch.
2. Record the marker digest and verify actual Unreal ll125 scene announcements against it for initial connection, selective reconnect and clean import. Reject missing, temporary, mismatched or replaced evidence.
3. Preserve strict save, cold and clean checks. Document restaging and the remaining native rerun.

## Tests and checks to run
Run focused offline four-editor and Unreal controls, mutation tests, fragment and diff checks. No heavy builds, editor launches, stress or project writes.

## Risks and edge cases
The scene identity must stay constant even when the transport session changes. A matching marker alone cannot prove a native bake.

## Documentation to update
Harness README and round fragment.

## Outcome
Independent offline testing and read-only review completed. The 16 coordinator, 3 concurrent Unreal and 38 P4 controls passed. Hub owns relinking and the native rerun.
