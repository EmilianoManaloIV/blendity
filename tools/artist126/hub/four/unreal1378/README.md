<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Unreal 5.8 lane for the shared room

Run offline controls from the joined checkout with Python 3.11 or later.

~~~powershell
py -B -m unittest discover -s tests/artist126/unreal1378 -v
py -B -m unittest discover -s tools/artist126/hub/room_unreal -v
~~~

## Hub trial after reservation

Reserve the Windows build lock for staging and compilation. Use a new short disposable template outside checkouts, installations and projects. Record the joined commit, UE version, sender build receipt and build log. Stop on the first error. Never launch the template itself. Do not reuse a previous template or failed trial.

~~~powershell
$env:BLENDITY_UE1378_STAGE = 'D:/scratch/u1378-01'
$ue = 'D:/UE_5.8/Engine'
$editor = "$ue/Binaries/Win64/UnrealEditor.exe"
py -B tools/artist126/hub/four/unreal1378/adapter.py $env:BLENDITY_UE1378_STAGE
if ($LASTEXITCODE) { throw 'stage failed' }
& "$ue/Build/BatchFiles/Build.bat" LobbyEditor Win64 Development "-Project=$env:BLENDITY_UE1378_STAGE/Live/Lobby.uproject" -WaitMutex -NoHotReload
if ($LASTEXITCODE) { throw 'build failed' }
~~~

Release the build lock. Reserve the four editors, sender, GPU and timed window before starting the 1374 coordinator. Pass $editor for Unreal and inherit BLENDITY_UE1378_STAGE. Only the coordinator should call launch(root, mode, exe, prefs, run) and spawn the returned command, merging its environment overrides. Keep each root short. The live and clean directories start empty under the shared trial root. Offline uses the closed live directory. Avoid concurrent calls into this adapter.

The native ticker uses the P4 editor module with automatic discovery off. It creates a blank /Game/Room1312 or waits for that exact saved map offline. The ready file gives the run and editor PID. The coordinator must check the child PID, atomic requests and results, sender and relay endpoints, connection overlap and process exit codes. Keep the same endpoint through saved. Send changed after the ceiling edit, then reconnect one lane at a time. Send deleted after deleting editable 12. Keep the sender running through bake. Wait for exit before reopening. Offline skips the client tick and requires zero sender and port. Clean starts from an empty project on the final state. Verify with adapter.verify(live_root, clean_root, run) after all processes exit. Retain the requests, results, build and stage manifests, Content, before.json, raw baked and offline observations and Live/Saved/Logs.

Use an external wall clock watchdog, including during bootstrap, compilation, blocking saves and shutdown. Allow up to 45 minutes for the coordinated run within the reserved window. Bound each ready wait, barrier and exit separately. Fail on timeout, early exit, PID drift, missing evidence or lost peer. Signal each lane with an abort file, then terminate only the tracked disposable child trees after a bounded grace period. Preserve the failed run and inspect the last request and editor log. Never terminate an unrelated editor.

## Evidence boundaries

The adapter checks native editor LOD0 meshes, material sections and decoded map bytes, UV0, transforms, actor identities and camera attachments including 40. It compares the deleted and clean results without requiring identical transient object paths. It checks the bake against the final live state and hashes Content before reopening. The changed texture oracle in expected uses the original ceiling key so P4 can apply its full geometry and binding checks to independently inverted RGB data.

This lane cannot certify the slow peer, concurrent timeline or sender provenance alone. It does not measure rendering, preview latency, collision or trigger retirement, reflection captures, lighting, UV2, paired recovery or packaged operation. Require separate evidence for those matrix cases.
