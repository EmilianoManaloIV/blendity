# Volume and traversal capture

Use a Hub engine window and disposable projects. Follow the [five baseline
procedures](../../vg124/live/README.md) with the joined bridge version
`1.2.5`. Keep the raw logs, screenshots, project copies, controller tracks,
scene and binary hashes, versions and commands. Use a shared test session
identifier per scene across the four peers. Run alongside 1130's ten-scene
matrix, retaining the mapping to its sessions and rejoin stages. These
additional files go in a separate RUN folder.

```powershell
py -3 -B tools/ll125/volumes/check.py RUN --sources ORIGINALS --revision (git rev-parse HEAD)
py -3 -B tools/ll125/volumes/test_check.py --sources ORIGINALS
```

ORIGINALS contains the three hash-pinned scenes. The second command uses
temporary synthetic captures only. The first returns zero only for 20 live
baseline exports and four valid supplements. It checks declared observations.
Verify provenance, simultaneous overlap, isolated peer recovery, saved data,
actual physics and live timing independently with 1130. Never synthesize
missing fields from the verifier. Missing capabilities block qualification.

## Supplemental capture

Write ENGINE.volumes.json with the same engine, revision, binary, session,
bridge, mode and source as ENGINE.mixed.json. Record the same new session across all peers after
disconnect in reconnectedSession. Normalize fixture IDs to decimal strings
using the retained map. Append these top-level fields from applied state.

1. In Mansion record labels in part order and profiles as group/profile
   pairs after assigning Gallery 100 to 42 and Alarm 101 to 43. In Mixed
   sample independentSolid at each of six checkpoints using a separate
   wall. Use physics queries where available and inspect Blender metadata.
2. In a separate copy create 66 distinct baked boxes on one owner.
   Record parts in numeric order after reconnect. Manually place a separate
   local box center at x = 125 mm. Record manualCentersMm in local space
   before wall rebake, after refresh and after saved-project reopen offline.
3. Use three isolated probes in trigger, primitive, mesh order. Record toggles
   as boolean triples with all enabled then only one disabled at a time in
   that order. Disable all, reconnect, cross all three and record
   disabledReconnect as trigger, primitive, mesh booleans plus events.
   Collect syncEvents across every load and reconnect, untaggedEvents from
   Freight architecture, and legacyActions from a peer without VG1.
   Re-enable and cross the trigger once for restoredEvents.
4. Record camera preset names outside, inside the locally bound hall, after
   disabling the binding, with a missing mapping and with a changed profile.
   Use local for the original preset and hall for the applied look. Blender
   uses on-demand preview only. Select the group and sample before,
   during and after the preview scope. Repeat with missing and changed bindings. For sensor 31 record sensorRefs across Room 1 load, Cell 2
   load, room unload, cell unload, reload and final unload. Count installed
   scope references, including shared ownership. Keep the actor inside
   across the first handoff, exit before unloading the cell, reload empty.
   Capture cellEvents and restoredEvents as ordered Enter and Exit edges,
   including any duplicates. For polling adapters record occupancy changes
   and retain raw samples. Keep periodic Stay samples separate.
5. Blender ends here with empty walks and no gameplay fields. Physics
   receivers use explicit local bindings and project-owned assets. Inspect
   Unity adapter winners, Unreal baked group handlers and Godot bound nodes.
   For water record boolean arrays for fog, tint, sound and water relative
   to dry defaults. Sample dry, pool A, shared seam, pool B, dry room,
   B again, last binding disabled inside B, then missing binding. For
   weather and navigation sample outside, inside, disabled inside and
   unbound. Record local or rain and open or blocked from the environment
   and actual path queries.
6. Preserve the 48 support paths and 1,400 helical rays in Northlight.
   Separately drive a real controller over each stair in the retained
   four-stair fixture order, ascending then descending. Record walks in
   that order, one entry like
   `{"stair":1,"direction":"up","method":"controller","ticks":180,"reached":true}`
   per direction (up, down). Count simulated ticks to the opposite landing.
   Keep failed attempts and traces. Raycasts and teleports cannot qualify.

## Joined sandbox for j1130

This is a separate five-scene regression. Run from a clean joined checkout.
Use a new short scratch directory for every attempt. The inputs below are
hash-pinned copies in the prior agent sandbox. Python 3.11 or newer is needed.
The first two commands only stage files and test against archived data.

```powershell
$p = 'tools/ll125/volumes'
$d = 'D:/blab/p125/s1133/live01'
$rev = git rev-parse HEAD
$old = 'D:/Blendity-agent-scratch/vg124'
py -3 -B "$p/sandbox.py" stage $d $rev --inputs C:/blab/p123/tune1006 --stairs "$old/hub-ue/stairs.txt"
py -3 -B "$p/test_sandbox.py" $d "$old/live/e5edc13d-b"
```

Only with Hub build and editor slots, use the matching full Windows build
with revision.txt and build/obj_release/sources.rsp. Set $build to that
directory. Use its exact toolset, library and RTC environment. The link
helper reads release objects, writes a local command file, and never runs a
full project build. Abort on any nonzero exit. Set $unity, $godot and
$blender to the approved console or editor executables.

```powershell
py -3 -B "$p/link_sender.py" $build $d
& "$d/link.bat" release tests
$ue = 'C:/Program Files/Epic Games/UE_5.8/Engine'
& "$ue/Build/BatchFiles/Build.bat" LobbyEditor Win64 Development "-Project=$d/Live/Lobby.uproject" -WaitMutex -NoHotReload
py -3 -B "$p/sandbox.py" run $d $rev --sender "$d/sender.exe" --unity $unity --unreal "$ue/Binaries/Win64/UnrealEditor-Cmd.exe" --godot $godot --blender $blender
```

Check stage.json, link.json and run/CASE for commands, logs, raw stage
observations and process exits. The sender opens saved disposable copies,
waits for four peers and requires each stage marker. The old engine-specific
route scripts now run from staged joined sources. Unity uses a loopback
LiveLinkStream and LiveLinkApplier in Play because the normal editor client
suspends. Godot and Blender feed local streams directly to their appliers.
Unreal uses the editor client and bakes on a new disposable map. Independently
exercise ordinary editor connections with 1130. Unity occupancy transitions
and Unreal Visit samples do not prove native callback delivery. Empty action
lists on unbound probes cannot establish bound callback or sync safety.

Inspect run/baseline.json and run/ENGINE.walks.json separately. Unity uses
CharacterController.Move, Godot uses CharacterBody3D with swept steps, and
Unreal advances CharacterMovementComponent on a spawned character in the
editor world. These are scripted movements. Inspect tracks for grounding,
obstructions and slide, then confirm gameplay in packaged builds. A failed
attempt stays in the raw directory. The harness never fills in supplemental
observations. Include observed walks in the supplements after independent
inspection and run check.py against the run directory with --sources pointing
to the staged sources folder. The full gate remains blocked until those
additional receiver observations are collected.
