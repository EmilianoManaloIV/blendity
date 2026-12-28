# 1252: First four-way milestone

- **Status:** passed for the first four-way room
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 097 belongs to hub.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** hub worktree. Use independent testing and review.
- **PR:** #556

## Goal

Run the same small room with all four receivers. Block wider integration on stale geometry, missing ownership or data loss.

## Scope

Plan 097 covers first four-way milestone. Coordinate with 008 First integration, 049 Unity scene bridge, 051 Unreal scene bridge, 053 Godot scene bridge, 055 Blender scene bridge. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/livelink.cpp`, `src/editor/livelink.h`, `src/editor/livelink_window.cpp`, `src/editor/editor.cpp`, `src/editor/editor.h`, `src/editor/panels.cpp`, `src/editor/editor_commands.cpp`, `src/editor/artist126/hub`, `tools/artist126/hub`, `tests/test_main.cpp`, `CMakeLists.txt`, `build.bat`, `build.sh`, `VERSION`, `tests/artist126/hub`, `stress/artist126/hub`. Use only the relevant subset.

## Acceptance criteria

1. Run the same small room with all four receivers. Block wider integration on stale geometry, missing ownership or data loss.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1252-first-four-way-milestone.md with the relevant guide changes under ADR 0123.

## Outcome

The independent quality reviewer accepted the room data on Windows at e9aee96ed. The reviewer verified all 28 result hashes and matched each request to its phase, session and editor process. The sender held Blender texture delivery while the other three editors finished the change. The updated Office Ceiling appeared on both rooms without changing the walls. Every receiver removed stair 12 and retained baked stair 23 and the nine expected owners. Each isolated reconnect, save, cold reopen and clean import preserved the measured room state.

The earlier failed saves and missing texture checks below cover the failure and retry path. The concurrent run changed an existing texture. Godot logged four leaked textures on live shutdown and two on clean shutdown. Track that separately under 1443. These observations apply to the instrumented room. Installed release packages and subsequent Unity and Blender lighting changes still require their own checks.

## Trial protocol

Pin a clean sender build, each bridge tree, the room fixture and the probes. Keep a separate disposable folder per destination. A bridge-only replay cannot satisfy this milestone. Use the same generated source from 1157 for each live run, withholding the ceiling texture initially. Confirm it appears with correct face assignment after restoration, with the original UV layout and separate wall material. Delete the source staircase and check both the remaining room and the receiver's native helpers. Save and reopen offline before confirming persistence.

Keep the receiver's own report and logs with the sender revision, actual process, project path and byte counts. Inspect the native object, material and region evidence independently before accepting a route. A new sender, bridge or relevant fixture invalidates the affected result. Retain failing trials for comparison.

- Unity uses tools/artist126/hub/room from 1163.
- Godot uses tools/artist126/hub/room_godot from 1283.
- Blender uses tools/artist126/hub/room_blender from 1284.
- Unreal uses tools/artist126/hub/room_unreal from 1285.

Final candidate acceptance is pending.
## First live diagnostic results

One Windows sender at 816a48338 drove the same corrected 1298 fixture into four disposable native projects. Each route ran separately. Godot and Blender used a93a9a83b, Unreal used abfdd1eb1, and Unity used 0c78ddf19. All four live verifiers passed after corrections. Each route demonstrated restored ceiling texture, room mesh assignments and removal of the source stair. The Unity 128 by 128 captures differed from their flat controls at all 16,384 pixels before and after deletion. No second UV channel exists in this fixture.

Retain the early failures. Native .mat names followed file stems, the Godot reconnect capture was early, Unreal environment lights needed explicit ownership tracking, and Unity parent objects could have no MeshFilter. Unity untextured material names needed a receiver correction. Godot reported descriptors for unused slot 5 on the earlier sender. A later sender change addresses that case.

The first runs do not prove simultaneous links, render equivalence, paired modes, persistence after reopen or the final release candidate. Repeat on a common revision and independently review persistence before closing this task.
## Common Windows revision and cold reopen

Independent review accepted four separate Windows Full runs at 80e27e631. Unreal P5 and Blender, Unity and Godot P5b each recovered the missing Office Ceiling texture after reconnect. The wall retained its own material. After source stair deletion and offline reopen, the stair stayed absent and the remaining material assignments and UV0 persisted. This fixture has no UV2.

Godot P5b reported two leaked textures of 349,524 bytes each on shutdown. Two empty GLES3 editor controls and two more live and offline runs (P5c and P5d) finished without that diagnostic. Its cause remains unknown. Unity produced licensing diagnostics but completed both captures. Paired recovery and concurrent sessions require separate verification.

## Concurrent room result

Independent inspection accepted the Windows session at 3559fcf4c for the room milestone. A single sender had four active connections at the edit and deletion. Unity 2022.3.22f1, Godot 4.7.2, Blender 5.2.2 and Unreal 5.8.4 each reported seven phases. The initial connections started at different times. The sender delayed delivery to Blender and the other three applications completed the edit while Blender waited.

All four receivers reconnected one at a time without dropping the others. Each saved the updated room after stair deletion, reopened without a sender and matched the clean import on the measured scene data. An independent audit rehashed all 28 results and matched their requests against the run, phase and process. Earlier failures exposed missing durable source identity in the Unreal fixture and reentrant saving in the Godot observer. The repeat included both corrections.

This covers scene data on the canonical room. Paired delete confirmation and Undo, populated lightmap UVs, retired physics, rendered parity, throughput and installed builds require separate evidence. Keep Unity recovery open until its paired trial completes. Recheck changed receivers on the combined candidate before release.
