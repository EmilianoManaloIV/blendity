# Offline receiver checks

Run `python run.py plan.json NEW_DIRECTORY` from a clean scratch project with a Hub slot.
The plan is trusted executable input. Paths are relative to the working directory.
Use `python -m unittest discover -s tools/ll125/offline` for synthetic controls only.

Save the live scene and native overrides. Close the sender and editors, disconnect the link,
disable reconnect and isolate the test process from the network. Supply an independent
`guard` command that returns zero only after checking sender absence and isolation.
Keep its output and inspect the network and process logs across both launches.
Never point the build at a working project. Example plan with site-specific commands:

```json
{
  "target":"unity", "profile":"URP", "revision":"439a18a37aaf1b1869e652c4be4fb89f9c56d363",
  "fixture":"Mansion.unity", "bridge":"com.blendity.livelink-1.2.5.tgz",
  "guard":["python","check_isolation.py"],
  "build":["Unity.exe","-batchmode","-quit","-projectPath","C:/scratch/Mansion","-executeMethod","Offline.Build"],
  "entry":"Mansion.exe", "launch":["{entry}","-logFile","-"],
  "state":{"v1/house/room/i1/wall":{"revision":"2","geometry":"mesh7","lighting":"native",
    "materials":["local"],"lods":[0],"groups":["Gallery"],"overrides":["paint"]}},
  "bindings":["alarm"], "actions":["alarm"]
}
```

The build writes into the empty BLENDITY_PACKAGE directory. Use a relative entry inside it.
Commands run directly with optional positive integer timeout in seconds per command (default 1800).
Use an instrumented fixture with a local probe in the saved scene. No probe ships in the bridge.

- Unity build method calls BuildPipeline.BuildPlayer on the saved scene. Fail on unsuccessful BuildReport.
- Unreal run RunUAT BuildCookRun -project=... -build -cook -stage -pak -package -archive -archivedirectory={package} with the test map. Launch the staged game directly.
- Godot use godot --headless --path ... --export-release "Windows Desktop" "{package}/Game.exe". Include the exported PCK.
- Blender omit build and entry, use fixture ending in .blend and launch ["blender","-b","{entry}","--python-exit-code","1","-P","probe.py"]. Use packed resources. Set bindings and actions to [].

Each launch writes UTF-8 JSON at BLENDITY_OBSERVATION with nonce from BLENDITY_NONCE,
connected false, startup_actions [], observed state, bindings and actions shaped as in the plan and
checks {"movement":true,"collision":true,"triggers":true,"effects":true} for games or
{"preview":true,"metadata":true} for Blender. Also write a PNG to BLENDITY_FRAME
and a nonempty event log to BLENDITY_TRACE. Exit after flushing. Record actual observations,
including an unbound trigger attempt and restoration after exit. Only local callbacks
may appear in actions, in exact order. Blender never runs game callbacks.

Pin expectations independently from the source and local edits. Include every managed identity,
use stable content identifiers for geometry, material slots and lighting assignments,
and retain additional fields such as UV2 digest, owner, collider and LOD thresholds for exact comparison.
Empty lists represent verified absence. Cross-check native routes with 1131, events and traversal
with 1133, and bridge archive hashes with 1139. Repeat per scene and supported profile.
Report success means the submitted observations matched. The runner trusts the guard and probes,
checks non-interlaced RGB8 or RGBA8 PNG chunks and scanlines up to 8192 per side and cannot prove pixel fidelity, network isolation or native execution.
Review both frames, traces and command logs before crediting any case. On interruption inspect
for surviving engine children and retry with fresh scratch paths. Never reuse partial evidence.

For the joined native drivers use [native/README.md](native/README.md).
Their plan replaces state with native, fixture_sha256 and owners. Each engine writes
its own inventory and event trace in observation.json. The external guard checks isolation.
