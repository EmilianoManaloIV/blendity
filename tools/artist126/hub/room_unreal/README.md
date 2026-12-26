<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Unreal room readback

Round 1285 supplies the Unreal leg of plan 097. Use Python 3.11+ from the joined checkout root. The offline tests exercise staging and rejection paths only.

```powershell
py -B -m unittest discover -s tools/artist126/hub/room_unreal -v
```

Only the Hub should run the following trial with a reserved UE 5.8 Windows editor, build and GPU slot. Use a new short scratch path outside projects on every attempt. Set the engine root and full pinned sender executable to the approved builds. Record their versions, the joined Git revision and build output. Stop at any error.

```powershell
$p = 'tools/artist126/hub/room_unreal/room126.py'
$t = 'D:/scratch/room1285-01'
$ue = 'D:/UE_5.8/Engine'
$editor = "$ue/Binaries/Win64/UnrealEditor.exe"
$sender = 'D:/build/Blendity-full.exe'
py -B $p stage $t
if ($LASTEXITCODE) { throw 'stage failed' }
& "$ue/Build/BatchFiles/Build.bat" LobbyEditor Win64 Development "-Project=$t/Live/Lobby.uproject" -WaitMutex -NoHotReload
if ($LASTEXITCODE) { throw 'editor build failed' }
py -B $p run $t --sender $sender --editor $editor --frames 3000
if ($LASTEXITCODE) { throw 'trial failed' }
py -B $p verify $t --sender $sender --editor $editor
```

Staging uses the 1157 generator and the ll125 disposable Lobby project helper. It replaces the scratch volume probe, counts sync and delete messages in the copied applier and observes the normal editor module tick with automatic discovery disabled. No shared plugin installation is needed. Keep the staged project private and use it only through the runner.

The runner opens Entry in one editor. Task 1163's sender routine publishes each loopback port after checking the sender PID in the trial's discovery file. It opens the same scene twice. First it withholds the ceiling PNG, then it restores and verifies the copy before reconnecting and deleting Staircase. The probe waits for synchronization and a quiet interval before recording each state. If a capture times out, inspect sender logs, editor.log and Live/Saved/Logs. For an edit arriving too early, increase --frames in a fresh trial. Never reuse a failed directory.

Inspect 0.json (white ceiling fallback), 1.json (restored) and 2.json (deleted) alongside receipt.json and stage.json. The verifier checks owner labels and stable actor GUIDs, parent attachments and both cameras, distinct mesh assets, the indexed LOD0 corners against source face positions and UVs, native material bindings and RGB tints, base pixels, wall normal and packed roughness pixels. It checks for unexpected world actors, duplicate mesh components, retained stair faces and lost survivors. The source supplies UV0 only. Extra reserved render slots are ignored, while the imported description must contain exactly one channel. Additional lightmap UVs need a separate fixture.

A receipt detects accidental drift. Credit only a witnessed live run on the recorded build. A timeout, unsupported binding, changed evidence or missing observation blocks acceptance. This check covers transient editor data across reconnect. Saved-level reload, rendered pixels, timing, colliders and simultaneous four-editor operation need separate Hub evidence.

## Environment ownership

Round 1307 requires a fresh stage and editor build. Each snapshot records the GUID of the sole transient sky in the current receiver's `environment_0` group as `environment`. The probe requires that exact actor in the editor world, separate from the legacy sky. Its first weak reference must expire on reconnect. The replacement must survive stair deletion. Any unmatched actor still fails the trial, including another sky. Older captures lack this evidence and cannot qualify.

## Opt-in level persistence (1312)

For the Hub only, reserve the same slots as above. Use a fresh path outside all projects and a fresh editor build. Set $ue, $editor, $sender and $p as above. Do not open this staged plugin in another project. Leave earlier trials intact.

```powershell
$t = 'D:/scratch/room1312-01'
py -B $p stage $t
if ($LASTEXITCODE) { throw 'stage failed' }
& "$ue/Build/BatchFiles/Build.bat" LobbyEditor Win64 Development "-Project=$t/Live/Lobby.uproject" -WaitMutex -NoHotReload
if ($LASTEXITCODE) { throw 'editor build failed' }
py -B $p run $t --sender $sender --editor $editor --frames 18000 --persist
if ($LASTEXITCODE) { throw 'inspect saved evidence before any fresh attempt' }
py -B $p verify $t --sender $sender --editor $editor --persist
if ($LASTEXITCODE) { throw 'offline verification failed' }
```

Staging and verify never launch an editor. Without --persist the runner checks only the three live snapshots. The opt-in run starts on a new blank editor level, performs the original missing, restored and deleted observations, then calls Unreal SaveMap for /Game/Room1312. A successful save records the trial token in saved.txt. After both senders and the first editor exit and live verification passes, the runner opens Live/Content/Room1312.umap in the same Lobby project with separate preferences. The offline module skips client tick and connection requests. It reads level actors and native assets without using the live applier or replaying messages.

Keep receipt.json, the three live captures, saved.txt, the map, offline.json, offline-receipt.json, offline.log and Live/Saved/Logs/RoomOffline.log. The offline receipt binds the map and original receipt before reopen and the new capture after exit. Use verify without --persist to isolate live failures. Inspect offline extras for invalid components and unexpected meshes. An empty items array fails even if the map saved successfully. Owner 12 and slot 4 on mesh 10 must be absent. The baked stair on mesh 20 stays. Surviving tags, actor GUIDs, labels, parents, positions, UV0, per-slot material paths, colors and supported BGRA8 maps must survive. A changed material path or unsupported pixel format blocks credit. This check does not qualify offline lighting or camera components.

The current bridge spawns transient actors and creates transient meshes and dynamic materials (BlendityLinkApplier.cpp). Expect lost owners on ordinary save until verified otherwise. Copy selected mesh in LinkStaticAssets.cpp needs pre-saved materials and creates a separate actor. The probe never substitutes those copies or synthesizes assets. Report the live and offline results separately to the receiver owner.
