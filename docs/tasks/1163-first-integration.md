# 1163: First integration

- **Status:** harness reviewed, live transfer pending
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 008 belongs to hub.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** hub worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Send the room to Unity with a minimal final update. Reconnect after a missing texture and delete one item. Compare slot identity, cleanup and the visible frame.

## Scope

Plan 008 covers first integration. Coordinate with 002 Room fixture, 005 Revision rules, 007 Measurements. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/livelink.cpp`, `src/editor/livelink.h`, `src/editor/livelink_window.cpp`, `src/editor/editor.cpp`, `src/editor/editor.h`, `src/editor/panels.cpp`, `src/editor/editor_commands.cpp`, `src/editor/artist126/hub`, `tools/artist126/hub`, `tests/test_main.cpp`, `CMakeLists.txt`, `build.bat`, `build.sh`, `VERSION`, `tests/artist126/hub`, `stress/artist126/hub`. Use only the relevant subset.

## Acceptance criteria

1. Send the room to Unity with a minimal final update. Reconnect after a missing texture and delete one item. Compare slot identity, cleanup and the visible frame.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1163-first-integration.md with the relevant guide changes under ADR 0123.

## Outcome

### First executable check

Provide a reusable verifier in tools/artist126/hub/room for observations from an isolated Unity editor. Use a real generated room and separate sender, record source hashes, imported geometry, face assignments, texture samples, render difference against a flat control, receiver process and epoch, mesh identifiers on reconnect, retirement of a staircase and its helpers and survival of the room. Reject absent and stale observations. Keep synthetic controls separate from live evidence. Do not use an owner scene. Coordinate task 002 fixture and task 007 trace shape. Verify each phase against the pinned product build as it becomes available.

### Candidate and evidence

The Hub worktree at base `727fe12adfed8370659e21271e9b94654251219c` adds [the harness and reproduction steps](../../tools/artist126/hub/room/README.md). It uses the existing `perf frames`, `select` and `delete` commands in `src/editor/editor_commands.cpp`, the Unity bridge's `LiveLinkClient.Connect` and `LiveLinkApplier.Objects` and `Counts`, and the owned mesh GUID from `LiveLinkWorld.StoreMesh`. The final delete stays on the restored connection. No new protocol or product code.

Windows ran `py -B -m unittest discover -s tools/artist126/hub/room -v` with `ROOM126_TEST_FIXTURE` pointing to task 1157's generator (SHA-256 `58afd1aa419544446547d141b2b71a4df6413b7e692f95a9c593c2324b7bc5a6`). All fourteen tests passed, including five negative controls reproduced before repairs. Source generation and verification used the real fixture. Receiver records and frames were synthetic controls. The standalone C# probe compiled using Unity 2022.3.22f1 Roslyn, that editor's managed APIs and prior s1148 bridge assemblies.

Independent review confirmed connection isolation and bounded process cleanup after repair. The timing guard needs a live trial. Joined builds, the reserved Unity run, receiver matrix and actual task 007 timing and transfer traces remain with the Hub. No Unity launch, live result or stress measurement is claimed. The probe's legacy message counters cannot measure extension traffic.
