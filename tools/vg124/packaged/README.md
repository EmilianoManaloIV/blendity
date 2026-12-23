# Packaged lobby verification

Hub only. Use a short new scratch path, a clean joined revision, isolated profiles,
no running Blendity sender or editor connection, and trusted local argv. A config
runs programs with your permissions. Do not load one from a scene or network.
Keep engine licenses and export templates in Hub-managed profiles. The harness
does not close applications, enforce network isolation or check the Git checkout.
Record engine versions, process isolation and the joined SHA with the report.

Run from the joined root with Python 3.9+.

~~~powershell
py -3 -B tools/vg124/packaged/test_verify.py
py -3 -B tools/vg124/packaged/verify.py --fixture tests/fixtures/vg124/lobby.json --revision (git rev-parse HEAD) --config D:/scratch/config.json --out D:/scratch/new-run
~~~

Replace the illustrative absolute paths below. Keep one config entry per available
pipeline. Missing entries are unavailable. Any failure or omission returns nonzero.
Each build runs once. Each game executable runs twice in independent processes.
Blender runs separately in two factory profiles. Allow up to one hour per process.
Preserve candidate.json, report.json, phase logs, inputs and outputs together.
A partial report cannot pass. Rerun when the joined revision or fixtures change.

~~~json
{
  "unity": {
    "build": ["C:/Unity/Editor/Unity.exe","-batchmode","-nographics","-quit","-projectPath","D:/scratch/UnityLobby","-executeMethod","LobbyBuild.Bake","-logFile","-"],
    "run": ["{artifact}","-batchmode","-nographics","-logFile","-"]
  },
  "unreal": {
    "build": ["py","-3","-B","D:/joined/tools/vg124/packaged/unreal/build.py","C:/UE_5.8/Engine","D:/scratch/Blank/Blank.uproject"],
    "run": ["{artifact}","/Game/PackagedLobby","-nullrhi","-unattended","-stdout"]
  },
  "godot": {
    "build": ["py","-3","-B","D:/joined/tools/vg124/packaged/godot/build.py","C:/Godot/Godot_console.exe"],
    "run": ["{artifact}","--headless","--quit-after","600"]
  },
  "blender": {
    "build": ["C:/Blender/blender.exe","-b","--factory-startup","--disable-autoexec","-t","1","--python-exit-code","1","-P","D:/joined/tools/vg124/packaged/blender_probe.py"],
    "run": ["C:/Blender/blender.exe","-b","--factory-startup","--disable-autoexec","-t","1","--python-exit-code","1","-P","D:/joined/tools/vg124/packaged/blender_probe.py"]
  }
}
~~~

* Unity requires a licensed Unity 2022.3 editor with Windows standalone support.
  In a fresh empty scratch project copy bridges/unity/com.blendity.livelink
  under Packages and this directory's unity folder under Assets, preserving
  Editor. Keep physics auto-simulation enabled. The sample persists UnityEvents
  between snapshots and measures a local audio channel with baseline zero
  and target one to read influence directly.
* Unreal requires UE 5.8, the matching C++ compiler, Windows SDK, UAT and a
  disposable blank C++ game template outside the output directory with a matching project and editor target,
  default local player controller, no existing Blendity plugin, and default
  plugin discovery enabled. The wrapper copies the template and joined plugin,
  adds probes only in scratch, bakes into a non-partitioned level, then cooks
  and stages a Development game. Keep audio listener updates enabled.
* Godot requires 4.7.2 and matching Windows x86_64 release export templates.
  The script stages the joined addon and exports a PCK embedded in the executable.
  A headless run of lobby.tscn alone checks persistence without proving export.
* Blender requires 5.2 and the joined metadata receiver. Reopen reads only the
  saved scene. No Blender gameplay callbacks are expected.

The editor receives VG_INPUT and VG_STREAM with two updates to group 100.
The local trigger for 42 stays bound, 43 changes to an unbound key, and 44
drives audio. No expected trace is given to the player. VG_RESULT is a fresh
file for each VG_PHASE. VG_ARTIFACT identifies the built game or saved file.
The runner checks group, profile IDs, versions, purposes, keys and trigger
bindings, ordered callbacks and action keys using the 1050 row format, and
all eight 1009 weights including the seam. It hashes the executable, Unity
player data, cooked Unreal containers and binaries or the saved .blend across
runs. This tests trusted samples. Hashes do not attest which revision was built.
Run the joined native 1055 test separately for the 1049 companion mapping.
