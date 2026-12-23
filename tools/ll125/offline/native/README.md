# Two native launches in a disposable copy

Use the parent [runner](../README.md) after the live inspection by j1130. These files
belong in the isolated test project only. Run from a local scratch path with working
offline engine licenses and dependencies. Save and close before hashing the fixture.
Do not modify the original project or run the build on an active Live Link scene.

Keep the parent plan fields except state. Add the following fields, replacing the
example values with the independent pre-close observations. Use the joined revision,
the SHA256 of the actual saved scene and the numeric bridge owner to 1064 identity map.
The static map ties each saved owner to its source. It cannot detect source reassignment
without the upstream identity check. Only test one linked mesh object per owner.
The runner compares all rows and rejects added, missing and repeated owners.

```json
{
  "fixture_sha256": "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef",
  "owners": {"41":"v1/house/room/i1/wall"},
  "native": {
    "meshes":[{"id":"41","geometry":"Wall:1","lods":[48,24],"materials":["Local"],
               "lighting":"live:(1.00000, 1.00000, 0.00000, 0.00000)"}],
    "lights":["Key:Point:1.0000"],
    "groups":["7"]
  },
  "bindings":["7"], "actions":["7"],
  "guard":["powershell.exe","-NoProfile","-File","D:/scratch/guard.ps1"]
}
```

Copy guard.ps1 into a disconnected Windows guest, with no external interfaces up.
It checks for Blendity-prefixed processes and active adapters before packaging and
around each launch. Disable discovery, automatic connections and the relay. Verify
the sender process name and keep isolation throughout. The guard samples two conditions.
It cannot detect a transient connection or another executable on loopback.
Use a host-specific guard for other platforms. Run
`py -3 -B tools/ll125/offline/run.py plan.json NEW_DIRECTORY` once per case.
Keep both observation.json event traces, PNGs, command logs and report.json.
Never promote a failed first launch to the reference inventory.

## Game setup

Use an active camera, a movable collision body named OfflineActor outside a saved
actor-enabled group, a transform named OfflineInside at its center, and an initially
hidden rendered object named OfflineEffect in view. In Unreal use Actor Tags for
these names. Keep actor and inside marker above a linked solid within five metres.
The body must overlap the group's sensor and pass its layer filter. Disable gravity
and other movement scripts. Use a trigger with enter and exit, no cooldown, once flags,
transition delay or preexisting handlers. Set bindings and actions to the single
group ID as a decimal string. The local test handler is the only requested action.

Each run observes an outside start, unbound entry, return outside, locally bound
entry and exit. It records the visible marker, a ray hit on linked geometry and
restoration. The screenshot is from the bound visit. Verify it shows the local effect.
This is a placement and ray test. Full controller traversal, unrelated startup actions,
other effects and concurrent group semantics need j1133 evidence. Run in a window
with rendering active. Keep player logs outside the hashed package directory.

### Unity

Copy OfflineProbe.cs into Assets and OfflineBuild.cs into Assets/Editor.
Use a kinematic Rigidbody with collider and a disabled Renderer on an active marker.
Save one trigger binding on the BlendityVolumeGroup with the matching local key.
Use the parent build command with OfflineBuild.Build, the absolute scratch project,
-batchmode -quit -logFile - and entry Offline.exe. Launch ["{entry}","-logFile","-"].
The fixture is the saved .unity file inside Assets. The driver reads BlendityLink.Id,
mesh name and submesh count, vertex counts per LOD, shared material names, active
groups, light type and intensity and the resolved lightmap page and scale/offset.
Use a non-VRChat build retaining the runtime link components.

### Godot

Copy offline_probe.gd into the project and add it as an autoload in the scratch copy.
Use a CharacterBody3D, a MeshInstance3D marker with string metadata offline_group
equal to the selected group ID and the persisted volumes/runtime.gd under the bridge root.
Export the fixture as the main scene with a Windows Desktop preset and all dependencies.
Use build ["godot","--headless","--path","D:/scratch/game","--export-release","Windows Desktop","{package}/Offline.exe"]
and entry Offline.exe. Launch ["{entry}"]. The probe reads blendity_id, mesh resource
name and surface count, vertex totals, active materials by class and resource name,
GI mode, override presence, visible light energy, LightmapGI paths and enabled group IDs.
Give local overrides unique resource names. The local marker listens to group signals.

### Unreal

Add OfflineProbe.h and .cpp to the scratch game's runtime module with dependencies
Core, CoreUObject, Engine, Json, RenderCore and BlendityVolumes. Enable the plugin.
The world subsystem starts automatically. Use a movable actor with a colliding root
and overlap events enabled, and a hidden-in-game marker. Persist the group with a
locally approved pinned trigger. Use durable static mesh actors with saved
BlendityId:<decimal> tags. Check the static-copy writer retains these before staging.
A transient preview or missing tag cannot satisfy the expected inventory.
Record mesh and material paths, LOD vertex counts, lightmap coordinate index,
resolution, shadow flag, lights and enabled group IDs. Validate actual baked GI
separately through 1131.

Run RunUAT.bat BuildCookRun through the operator's trusted build command with
-project=D:/scratch/Game/Game.uproject -platform=Win64 -clientconfig=Development
-build -cook -stage -pak -package -archive -archivedirectory={package} -map=/Game/Room.
Pin the corresponding .umap fixture. Use entry Windows/Game.exe for project Game
and launch ["{entry}","/Game/Room","-windowed","-unattended","-UserDir={run}/user","-abslog={run}/game.log"].
The runner expands {run} to the fresh launch directory, keeping logs and user data outside the package.

### Blender

Use the parent Blender launch with --factory-startup --disable-autoexec before -b,
the absolute path to reopen.py after -P and empty actions and bindings. Pack images.
The probe reads the attached blendity_id, polygon counts, LOD children, material names,
render engine, referenced images and lights. Each groups entry is the group ID,
owner and SHA256 of the sorted compact JSON group separated by colons. Obtain these
from the pre-close blendity_vg1 records. The camera renders a still without saving.
This checks metadata and preview only. No game callback or physics result is inferred.

## Interpretation

Compare named slots against distinct receiver-authored overrides. Name and count
checks cannot detect all same-name resource edits. Review the frames and original
resource evidence alongside the 1131 bake and 1139 package inventories. The probes
do not modify the bridges. A CPU control pass gives no native qualification.
