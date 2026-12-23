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
