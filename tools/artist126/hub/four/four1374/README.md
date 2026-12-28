<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# One room and four concurrent editors

Use Python 3.11+ at the root of the joined revision. Run offline controls first.

```powershell
py -3 -B -m unittest discover -s tests/artist126/four1374 -v
py -3 -B tools/artist126/hub/four/four1374/room.py D:/scratch/fixture1374
```

The second command only prepares the canonical room and the inverted ceiling copy.
Use fresh short paths outside all projects for every invocation. Never point a
probe at an existing artist project. Keep all P4 trials separately, including
the missing-map recovery case. This test starts with the ceiling present.

## Stage after Hub build clearance

Use a clean joined checkout containing 1374 through 1378, a matching full Windows
release object tree with revision.txt, and the same build flags and library paths.
Set $build to that tree, $dlls to its runtime DLL directory and $ue to UE 5.8 Engine.
Archive the complete SHA, build receipts, source and bridge hashes. Run from the
joined repository in a short-path shell with the same build environment.

```powershell
$four = 'tools/artist126/hub/four'
$sha = git rev-parse HEAD
$stage = 'D:/scratch/s1374'
py -3 -B "$four/four1374/room.py" $stage --stage $sha
py -3 -B tools/ll125/volumes/link_sender.py $build $stage
& "$stage/link.bat" release tests
$env:BLENDITY_UE1378_STAGE = 'D:/scratch/u1378'
py -3 -B "$four/unreal1378/adapter.py" $env:BLENDITY_UE1378_STAGE
& "$ue/Build/BatchFiles/Build.bat" LobbyEditor Win64 Development "-Project=$env:BLENDITY_UE1378_STAGE/Live/Lobby.uproject" -WaitMutex -NoHotReload -MaxParallelActions=4
```

Stop at any failure. Inspect link.json and both build logs. The sender uses
the real headless editor with a verification entry point. It exercises in-memory
material replacement and the editor delete command. It cannot qualify installed
binaries. This candidate trial requires 1.2.6 bridge hellos. Verify the exact
binaries and plugin copies independently because a version alone cannot identify a build.

## Run only with exclusive Hub editor and GPU clearance

Set $unity to licensed Unity 2022.3.22f1 Unity.exe, $godot to the 4.7.2 editor
executable (no console wrapper), $blender to Blender 5.2 blender.exe. Use
the adapters' documented disposable settings. Require an idle machine, release
of previous reservations, and an external process-tree watchdog **before**
starting Python. Use a Windows kill-on-close job scoped to this run, including
descendants. Bound staging, startup, every barrier, shutdown and verification
by the absolute slot end. Allow cleanup time. Set $seconds to the smaller of
2700 and the remaining budget less cleanup. Recompute immediately before launch.
The internal waits check the budget and cap discovery at 60 seconds, startup
at 420 seconds per wave and most barriers and exits at 180 seconds. Blocking
copies, native calls and subprocess trees require the external watchdog.
Signal abort with an empty RUN/abort file. Check for surviving owned children
and record release only after confirming idle. Never stop unrelated processes.

```powershell
@{revision=$sha; stage=$stage; dlls=$dlls; seconds=$seconds; unity=$unity; godot=$godot; blender=$blender; unreal="$ue/Binaries/Win64/UnrealEditor.exe"} | ConvertTo-Json | Set-Content "$stage/apps.json" -Encoding utf8
py -3 -B "$four/four1374/room.py" D:/scratch/r1374 --hub-slot "$stage/apps.json"
```

Each adapter.py implements launch(root, mode, exe, prefs, run) and
verify(live_root, clean_root, run). Each atomic MODE.ready and PHASE.result.json
identifies the run and native PID. Requests carry the sender PID and a dedicated
ephemeral loopback relay port. Offline requests carry zeros. Use an isolated
trusted machine. PID checks and client names correlate evidence but cannot
authenticate a hostile local process.

Inspect launch.json, timeline.jsonl (monotonic nanoseconds), native logs and
per-lane captures. Require four initial syncs, a held Blender frame until three
other changed results arrive, then one reconnect each in sequence. Require
delete 12 on every stream, baked 23 retained, saved process exits, a quiet sender
during cold reopen and fresh imports from that same final sender. Compare native
evidence through all four verifiers. A failed trial leaves diagnostics and no
observations.json. Retain the first failing run.

Delaying delivery tests receiver lag. It does not measure saturated socket
backpressure or input-to-display latency. Room observations leave matched renders
and manual visual review, moved lights, populated UV2, collision and asset
retirement, pairing, performance, other pipelines and release acceptance open.

## Persistent identity for the shared sender

Round 1399 requires a fresh stage and relink of the verification sender. An older sender that only opens room.scene negotiates a temporary scene. Unreal accepts previews from that source and refuses BakeScene.

Use the disposable sender copy only. The sender enables identity once before listening. The coordinator rejects pre-existing identity directories and checks sender/room.scene.ll125/identity before launching any editors. Preserve this file with the trial. Compare the identity SHA-256 in timeline.jsonl with unreal-identity rows for initial, reconnect, deleted, saved and clean. The relay reads each Unreal ll125 scene announcement without changing the bytes. The clean relay starts a new connection count. A new session must still announce the same scene. The coordinator checks the marker again before success.

Keep the original slot and watchdog requirements. A failed identity check requires investigation and a fresh trial. Do not substitute an identity manually or bypass the native save and offline verification.
