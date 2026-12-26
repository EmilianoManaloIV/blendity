<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Godot editor room check

Run offline controls from the checkout root with Python 3.11 or later.

```powershell
py -B -m unittest discover -s tools/artist126/hub/room_godot -v
```

Only the Hub should run the following after reserving editor and GPU time. Use the joined full Blendity executable and a non-portable Godot 4.7 editor executable that stays in the launched process. Choose an existing empty scratch parent outside projects and a new trial path without spaces. Keep the Git revision and binary build records beside the trial.

```powershell
$probe = 'tools/artist126/hub/room_godot/godot_room.py'
$trial = 'D:/scratch/new-room-godot'
$sender = 'D:/build/Blendity-full.exe'
$editor = 'D:/Godot/Godot.exe'
py -B $probe run $trial $sender $editor --frames 3000
py -B $probe verify $trial $sender $editor
```

This starts one Compatibility editor in a new project. A trial-only EditorPlugin polls the copied production link_client.gd against the open trial.tscn, with automatic discovery disabled. The 1163 sender runner verifies the local discovery PID and provides the loopback port. The first sender lacks the ceiling PNG. After capture the probe disconnects, the runner restores the PNG and checks the source copy. The next sender connects, waits a frame budget, deletes Staircase and waits for the Blockout. Only the initial sync on each connection is allowed. On timeout inspect godot.log and sender logs. If the edit beat the restored observation, increase --frames on a fresh trial. Do not reuse a directory.

Inspect 0.json, 1.json and 2.json alongside the connection requests and receipt. They contain editor ownership, native object IDs, tracked descendants, surface arrays and decoded RGBA bytes. UV entries contain native coordinates, GLB channel length and equality to the decoded channel. Fixture 1157 has no lightmap bake. Missing UV2 on both ends is reported separately. Use the stricter command below to require both sets everywhere. An unbaked run with zero UV2 surfaces cannot establish UV2 transfer.

```powershell
py -B $probe verify $trial $sender $editor --require-uv2
```

A receipt detects drift in a witnessed run. It cannot authenticate hand-written files. Credit only witnessed product transfers. This does not qualify rendered pixels, saving and reopening, lighting, performance, other renderers or simultaneous editors.
