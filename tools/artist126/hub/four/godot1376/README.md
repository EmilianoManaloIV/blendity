<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Godot 4.7.2 lane for the four-editor room trial

From the joined checkout, run the offline controls without starting an editor.

```powershell
py -B -m unittest discover -s tests/artist126/godot1376 -v
py -B -m unittest discover -s tools/artist126/hub/room_godot -v
```

## Reserved runtime only

Use the four1374 coordinator after Hub reserves the sender, all four editors and GPU. Supply the non-portable Godot **4.7.2** editor executable that remains the observed PID. Avoid console wrappers that create another process. Use a new disposable parent outside projects, with original source/room.json and changed.json from the coordinator. Keep the live and clean lane directories as empty siblings at first launch. No personal projects or installed add-ons.

From the joined root the Hub stages the verification sender, links it under its separate build grant, then uses the approved slot configuration. Use two distinct new directories.

```powershell
$driver = "tools/artist126/hub/four/four1374/room.py"
py -B $driver $stage --stage (git rev-parse HEAD)
# After Hub linking and slot approval
py -B $driver $trial --hub-slot $config
```

The coordinator runs these stages via adapter.py, with absolute Path arguments and one hex run ID. Each call returns argv, cwd and overrides for the child environment. Merge overrides into a copy of the environment. Capture stdout and stderr by stage outside the new lane directory. The editor command is `Godot.exe --editor --path <lane>/godot res://trial.tscn`. Only the observation plugin runs. It instantiates the copied production LinkClient with discovery disabled. The Compatibility renderer needs a graphical slot.

1. Call `launch(live, "live", exe, prefs, run)`. Check live.ready against the spawned PID and run. Keep all four editors on the same sender. Publish each phase.request.json atomically with run, phase, loopback relay port and sender PID. Wait for matching phase.result.json. Preserve all requests, results, logs, binary hashes and revision.
2. After initial, have the Hub relay withhold delivery to exactly one reader (Blender in four1374) for the ceiling change. Record a held frame, the other three changed results while blocked, release time and the lagging result. A delayed request alone provides no slow-reader evidence. Require all four changed results before sequential reconnect requests. The Godot plugin keeps polling between barriers, closes only on its reconnect request and expects a fresh binding and root. Track all sockets in the relay log.
3. After all reconnects, delete stair 12 in the sender, wait for deleted, then request saved while still connected. Require a zero exit. Preserve the saved trial.tscn. The coordinator then reopens offline before clean import.
4. Call `launch(live, "offline", exe, offline_prefs, run)` on the saved lane with a new PID. Send reopened with zero sender and port. The offline plugin creates no client. Require zero exit. The sender process remains alive for the next phase with no Godot relay during reopening.
5. Fresh clean import uses `launch(clean, "clean", exe, prefs, run)` and phase clean on the same final sender with a new project and session. Require zero exit and stop the sender. Check every ready and result PID against the actual spawned process, then call `verify(live, clean, run)`. For a retained run, repeat the verifier from this directory using the same checkout.

```powershell
py -B -c "import adapter,sys,pathlib as p; adapter.verify(p.Path(sys.argv[1]),p.Path(sys.argv[2]),sys.argv[3])" $live $clean $run
```

Use an external watchdog for startup, every barrier and exit, bounded by the 45-minute sender window. Detect early process exits, script errors and relay errors. On failure write abort in each lane and at the sender, resume any held relay, allow a short grace interval, then terminate only the recorded scratch children still running. Retain the first failed stage. A script load failure may prevent the plugin from seeing abort.

## Evidence and limits

The inherited P4 inspector reads active native materials and all 16 top-down RGBA pixels per 4×4 map. Check `meshes["10"]` and `meshes["20"]` slot 2 base.rgba for the original and inverted image, and slot 1 for the unaffected walls. Match slots, triangles, UVs, optional UV2, unit normals and native ownership. Track every stair descendant through live deletion, require one delete and retain 23. Compare cold and clean native surfaces with saved data. Ignore only generated camera name suffixes across imports, retaining parent and type. Offline content still uses exact saved names.

This measures texture regions, not camera renders. It does not prove lighting, other renderers, populated UV2, collision physics, shape keys, paired recovery, preview latency or GPU performance. The relay and Hub process records are essential for concurrency evidence. The adapter alone cannot establish overlap.
