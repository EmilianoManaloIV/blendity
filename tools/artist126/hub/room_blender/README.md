<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Blender Office Ceiling trial

From the joined checkout root on Windows, run offline rejection tests with Python 3.11 or newer.

```powershell
py -B -m unittest discover -s tools/artist126/hub/room_blender -v
```

Only the Hub runs the following after reserving the native and graphics slots. Use a full Blendity executable that stays in its own process, Blender 4.5 or newer with session_uid, and an unused directory under an existing scratch parent outside projects. Keep the checkout revision and build hashes with the run. No add-on installation is needed.

```powershell
$runner = 'tools/artist126/hub/room_blender/run.py'
$trial = 'D:/scratch/room-blender-001'
$sender = 'D:/build/Blendity-full.exe'
$blender = 'D:/Blender/blender.exe'
py -B $runner run $trial $sender $blender
py -B $runner verify $trial $sender $blender
```

The runner prepares the task 1157 room, copies the bridge and starts one factory-empty Blender. Task 1163 smoke.send runs two senders against a disposable copy. The first lacks the ceiling PNG. The second restores it and runs the select Staircase and delete commands after a frame delay. The probe connects only to each requested loopback port after checking the discovery PID. It drives the product LINK.tick on the main thread and observes on_mesh payloads without changing them.

Inspect blender.log, both sender logs, connect0/1.json and snapshots 0/1/2.json for missing, restored and deleted states. Compare native mesh ownership, UVMap and any transmitted Blendity UV2 against the decoded GLB, active shader links and packed texture pixels against room.json, then check the stair family and surviving assignments. Absence of a second transmitted layer provides no proof of UV2 transfer. A missed stage fails the run. Retry with a fresh path and a larger --frames budget if necessary.

Keep the receipt with the entire trial. Rechecking verifies hashes and observations against the same candidate. Credit only a witnessed native trial. This probe covers editor data. Render comparisons, timing and broader four-engine qualification remain separate Hub checks.

## Diagnosing active surfaces

In blender.log, each changed `active slots` record lists the polygon count and native and sender material keys and names by owner and active index, plus requested maps. A null entry indicates an incomplete assignment. These lines are diagnostics only. A disconnect repeats the last rejected observation.

Blendity loads material assets under their filename stems. Use the aligned task 1298 fixture in the joined checkout for the next native trial. For example, owner 10 slot 2 needs `Office Ceiling.mat` to produce the expected `Office Ceiling` name. The old `office-ceiling.mat` stem remains a mismatch. Use a fresh trial directory.

## Optional destination save and reopen (1311)

With the same Hub reservations, executable variables and runner above, choose another unused scratch path.

```powershell
$trial = 'D:/scratch/room-blender-persist-001'
py -B $runner run $trial $sender $blender --persist
py -B $runner verify $trial $sender $blender --persist
```

After stage 2 the probe disconnects and saves room.blend. Once both senders and the first Blender exit, the runner renames source and sender to sibling .detached folders for the duration of a fresh factory Blender in offline mode. The second process opens only the saved room with scripts disabled and uses the copied bridge's adoption code without connecting. Preserve offline.log, offline.json and room.blend alongside all ordinary trial evidence. If the runner itself is forcibly interrupted, retain any detached folders for diagnosis and retry in a new directory.

Verify launches no editor. It checks recorded persistence automatically and --persist also rejects a plain trial. Compare durable mirror, owner properties, mesh geometry stamps, UVs, face slots and packed pixels across processes. Session UIDs apply only within the live process. A new run requires a new directory even after failure.
