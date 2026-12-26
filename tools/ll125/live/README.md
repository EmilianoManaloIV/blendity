# Four simultaneous receivers

Only collect with a Hub slot. Start with mansion. Repeat for each ID from the
1126 gallery after verifying the gallery against originals. Use clean scratch
projects, one joined Blendity process and all four matching 1.2.5 plugins on
one synchronized clock. Keep source files unchanged. Save the engine logs,
screenshots, ownership maps, package hashes, commands and exit codes alongside
each capture. Keep single-peer, replay, old-plugin, packaging, offline and
reverse experiments separate. Those are independent qualification gates.

    py -3 -B tools/ll125/live/verify.py RUN GALLERY FULL_JOINED_GIT_SHA > report.json
    py -3 -B tools/ll125/live/test_live.py -v

Use a fresh RUN directory. Exit 0 requires 40 passing rows. Any unavailable
receiver blocks all four rows for its scene. The first failure identifies the
input to fix. A pass means the supplied observations agree. This tool neither
runs editors nor authenticates the operator or the origin of captures.
The synthetic fixture in test_live.py illustrates the format only.

## Capture

Prepare a source observation sheet before looking at receiver results.
Choose a fixed surviving mesh and UV2, five editable targets, a separate
disposable linked owner and unrelated native controls (override, manual
collider or Blender metadata, unmanaged data). Record IDs, units, coordinate
conversion, precision and supported material/light mappings in the sheet.
Run gallery actions in copies. Use additional controlled edits for missing
targets. Never substitute expected values for an unsupported or absent read.

Start tracing before connecting. Capture session announcements and a receiver
sequence number at each post-apply inspection, including a new inspection
of unchanged peers after recovery. Use a local monotonically increasing
inspection counter within each session if the engine lacks one. This counter
does not measure transport ordering. Inspect Unity objects after LiveLinkApplier,
Unreal actors after pending updates flush, Godot nodes after sync_end and
Blender objects after main-thread application in Object Mode. Read actual
transforms, material slots, light values, camera, group membership or metadata,
mesh and UV2 contents. Normalize to source units and stable IDs. Hash the
unchanged local controls separately. Retain native dumps for independent review.

1. Connect all four. Take initial observations, then edit all five fields and
   wait for four changed observations.
2. Disconnect only the selected receiver. Record the disconnect time in both
   traces. Move the target again. Keep that peer down until the other three
   show the new transform.
3. Reconnect, wait for a fresh session and inspect all four again. Delete
   just the disposable owner, verify absence including duplicate instances,
   inspect the surviving controls, then end the recording before shutdown.

## JSON contract

UTF-8 files under RUN/<gallery-id>/. Common fields for source.json and each
<app>.json are mode (live), scene (gallery ID), binding (actual session scene
token), sender (unique process run ID), revision (joined lowercase SHA),
binary (SHA-256 of sender executable or installed bridge bundle respectively),
version (application version), hardware and command. Use the same builds across
all scenes. Apps are unity, unreal, godot and blender.

source.json adds drop (app), inputs (scene and json SHA-256 of the matching
gallery files), ms (positive integer milliseconds from a common epoch keyed
by initial, changed, down, isolated, up, rejoined, deleted, end in strict
order) and states keyed by initial, changed and isolated. Each state has
nonempty strings transform, material, light, camera, group, owner (disposable
ID), asset (survivor ID), mesh and uv2 (normalized signatures). Extra probes
are compared exactly too. Rejoined repeats isolated. Deleted changes only
owner to JSON null. Stage times open observation windows. Finish each set
before the next action.

<app>.log is the normalized receiver trace object containing mode, scene,
binding, sender, revision, binary, app, peer, disconnects (array of observed
disconnect times, empty except one down time for drop), reconnects and events.
Record every observed connection after the initial one in reconnects. Require
an empty array except for the dropped peer, whose single reconnect must occur
at or after up and by the rejoined inspection. Record actual socket times,
including automatic reconnects, even if no inspection ran during the outage.
<app>.json is the inspection export with common fields, app, peer, origin
(receiver), profile, project (distinct scratch path), bridgeVersion (1.2.5),
raw (SHA-256 of the trace) and matching events. Each event has stage,
session (opaque binding), seq (positive inspection number), ms, local
(SHA-256 of native controls) and state. Use initial, changed, isolated,
rejoined and deleted in order, skipping isolated only on the disconnected
peer. Preserve full native logs separately, including errors and fallbacks.

## Joined capture through the loopback relay

Use Python 3.10+ and a fresh scratch path. The default stage builds the seven
repository cases from the 1126 writers. Northlight, Freight and Festival need
a verified ten-case 1126 gallery supplied by the Hub. Pass its directory with
--verified-gallery when preparing a fresh full run. Never point a project at
the reference gallery. The four empty app directories reserve scratch paths
for the engine owners to initialize. Each needs a clean project per scene.

    py -3 -B tools/ll125/live/stage.py SCRATCH
    py -3 -B tools/ll125/live/relay.py SCRATCH/wire mansion SENDER_PORT --drop unity
    py -3 -B tools/ll125/live/verify.py SCRATCH/run SCRATCH/gallery REVISION --wire SCRATCH/wire

Start the relay only during a Hub slot. Open the sender copy in SCRATCH/sender
and follow the matching JSON setup. Disable discovery and automatic reconnect
in isolated profiles. Point all four clients manually at the printed loopback
port. Use --listen PORT for a fixed port. The relay connects only to the
specified local sender, forwards actual hello and return traffic, and stores
per-connection .client, .bin and .returns files. Keep these private. It limits
JSON lines to 4 MiB and aggregate payload capture to 512 MiB. Use a new run
after any failure or interrupted frame. This is unsuitable for benchmarking.

Use Enter **before** each named action. Mark initial after all four clients
bind and finish sync, then take the initial inspections. Mark changed before
editing. Wait for all observations and transfers to settle before down. Down
closes only the chosen socket. Wait until that receiver logs disconnection
before marking isolated and moving the surviving object. After the other
three applied snapshots, mark up to permit manual reconnection. Mark rejoined
after fresh sync and binding, then take the four recovery observations.
Mark deleted before deleting the disposable object. End after all inspection
exports and transfers finish. Do not switch scenes within a relay process.

Use end.json ms values (Unix milliseconds) in source.json. Receiver clocks
must use the same epoch. In relay mode the observed disconnect can lag down
but must precede isolated. Keep the initial peer in the inspection header,
including when reconnect generates a new peer. Supply each actual session
in the matching event. The joined --wire check compares those sessions, raw
stream hashes, isolation transform counts and deletion counts with stage
records. It supplements the separate inspection exports in SCRATCH/run.
Neither relay counts nor acknowledgements establish applied editor state.

    py -3 -B tools/ll125/live/test_relay.py -v

The CPU test uses four loopback sockets, synthetic sender records and the
repository Blender hello writer and stream parser. It starts no editors.

## Automatic joined driver

Use Python 3.11+ on Windows. Prepare a disposable short path with no spaces
for each run. Use an integrated checkout containing the 1133 volumes tools
and matching joined receiver sources. The two preparation commands below
only copy files and verify hashes. GALLERY is the verified ten-pair reference,
SCRATCH the stage.py output created with --verified-gallery, and BASE a
new project directory. The driver uses one fresh scene per invocation.

    py -3 -B tools/ll125/live/projects.py JOINED BASE
    py -3 -B tools/ll125/live/driver.py BASE SCRATCH GALLERY

The templates reuse the 1133 Lobby project and sender-only link procedure.
Use the **same joined revision** for the release object tree, staged sources
and engine builds. After the Hub grants the required build and engine slots,
run these PowerShell commands with absolute paths in the variables.

    py -3 -B "$joined/tools/ll125/volumes/link_sender.py" $build $base
    & "$base/link.bat" release tests
    & "$ue/Build/BatchFiles/Build.bat" LobbyEditor Win64 Development "-Project=$base/Live/Lobby.uproject" -WaitMutex -NoHotReload -MaxParallelActions=4
    @{unity=$unity; unreal="$ue/Binaries/Win64/UnrealEditor-Cmd.exe"; godot=$godot; blender=$blender; dlls=$dlls} | ConvertTo-Json | Set-Content "$base/apps.json" -Encoding utf8
    py -3 -B tools/ll125/live/driver.py $base $scratch $gallery --hub-slot --scene mansion --executables "$base/apps.json"

Use full executable paths, the UE Engine directory and the release DLL
directory. Start with Mansion. Run other gallery IDs separately with fresh
projects and clean run and wire destinations. Avoid reusing an imported
project after the engine has changed its contents. If the joined revision
moves, stage fresh projects and link the matching binaries again.

The driver starts the production headless Editor and Link with a scratch
scene and four headless application processes. The UE console command is
compiled only into the disposable plugin. Godot runs its SceneTree client,
Blender polls its add-on client, and Unity pumps its editor updates.
The driver waits for sync and bindings, schedules the native sender edits,
checks snapshots at each barrier, drops Blender alone and waits for its
observed socket loss before moving the box. The same Blender process then
reconnects. Each capture gets a new folder. Treat timeouts, missing bindings,
wrong observations and nonzero exits as blocked. Inspect per-process logs
and exit.json before retrying. The shutdown grace period is 45 seconds,
then the controller terminates only its own remaining child processes.

The output under run/SCENE includes exact commands, input.scene, ids,
per-app numbered JSON observations and partial.json after controlled exit
and wire checks. The five indices are initial, changed, isolated, rejoined,
deleted. Blender skips 3. The automated comparisons cover absolute X
displacement in metres, existence of LL1130Delete, bound sessions and
on-wire transform and deletion counts. They cannot certify axis signs,
shading, gameplay or asset preservation. The relay retains original messages
and return lines separately. Keep all output private.

### Joined readbacks

Run both preparation and capture from the joined checkout containing all
five readback helpers. The project copier uses JOINED for these helpers.
The sender build must also see tools/ll125/live/readback/source.h in the
matching source tree. Preflight checks the staged files and gallery only.

After clean exit, the driver compares each connection's applied light,
material and environment receipts, native gradients, camera, light, mesh
counts and groups. It writes normalized/SCENE separately from run/SCENE.
Each normalized app.log indexes native JSON snapshots by hash. Preserve
the original engine logs, snapshots, launch.json and wire directories.
A missing measurement, stale local control or observation mismatch blocks
the case. For offline rechecking use a fresh output folder.

    py -3 -B tools/ll125/live/normalize.py SCRATCH REVISION NEW_OUTPUT --scene mansion
    py -3 -B tools/ll125/live/verify.py SCRATCH/normalized SCRATCH/gallery REVISION --wire SCRATCH/wire

Run the second command after all ten scenes. Mesh and UV2 signatures cover
unique quantized values, so they cannot verify topology or corner ordering.
The sender creates a disposable group before baseline when needed.
For separate visual preparation run the following against the same revision.
Unsupported stereo shots and unrendered jobs remain outstanding.

    py -3 -B tools/ll125/visual/stage_jobs.py JOINED REVISION GALLERY NEW_CAMERA_FOLDER

### Manual completion and fallback

If headless mode cannot expose a field, repeat the scene in isolated GUI
copies using the interactive relay above. Never fill missing observations
from the sender. Keep the independent rerun under its own run ID.

* Add LL1130Box and LL1130Delete cubes, a point light LL1130Light and a
  perspective LL1130Camera. Stage the gallery-specific actions and probes.
  Set box X to 1 m, linear RGB to (0.8, 0.2, 0.1), light intensity to 2
  and vertical field of view to 55 degrees. Add a local control material
  and manual collider or Blender metadata on a separate survivor.
* At changed set X to 2 m, RGB to (0.1, 0.2, 0.8), intensity to 4 and
  vertical field of view to 65 degrees. Toggle the first volume group.
  If none exists, create a scratch group before baseline and record its ID.
  At isolated move X to 3 m. Reconnect Blender, then delete LL1130Delete.
* Inspect receiver-native values, coordinate signs, unit conversions,
  material and light responses, camera, group, ownership, mesh and UV2,
  local controls and any duplicate or stale actors at every relevant stage.
  Record unsupported fields as blockers. Use the full JSON contract above
  only with actual observations and all five checkpoints. Run verify.py
  with --wire on the completed independent evidence. A clean driver exit
  alone never grants a live cell.

### Recheck archived automatic inspections

The scratch Unity package includes test assemblies. Keep Unity Test Framework
1.1.33 in the disposable project manifest so those assemblies can resolve NUnit.

    py -3 -B tools/ll125/live/audit_driver.py SCRATCH REVISION > observations.json

Omit redirection for an interactive check. Pass --scene mansion for one
case. This reads existing driver captures without launching editors. It
compares individual snapshots with the combined export, checks the outage
and session timelines against the raw stream and counts feature receipts.
An exit of zero means the partial evidence is internally consistent. Read
rejected and unconfirmed receipts separately. In particular a refused
environment extension may leave the legacy world active. Inspect the
destination world before making a lighting claim.

### Read native values from extended probes

For captures made with the extended scratch probes, run the following after
the applications exit. Use --scene mansion for a single archived case.

    py -3 -B tools/ll125/live/native.py SCRATCH REVISION > native.json

The report includes receipt counts and observations for each stage. The
script returns 1 on a mismatch, 2 for unexercised groups with otherwise
matching readings and 0 only when all listed checks ran and matched.
A group-free source cannot demonstrate a group edit. Repeat with a separate
group-equipped scratch fixture to check those actions. Keep that evidence
distinct from the unmodified gallery.

The checks use scene-linear RGB. Unity Trilight and Godot procedural sky
colors are converted back to linear. Blender exposes its world ramp stops
directly. Compare the three colors with absolute tolerance 0.001. Unreal
approximates the gradient with a SkyLight. Compare only its upper and lower
tints with tolerance 0.006 to allow for stored color quantization. Check
the environment strength separately. Retain the actual frame and peer
receipt for each session, including the reconnect.

The camera changes from 55 to 65 degrees vertically. Convert Unreal's
horizontal reading using its 16:9 aspect ratio. Inspect the doubled point
light in each engine's native units. Unreal records visible light intensities
as a list. Require one doubled intensity and unchanged remaining values.
This does not identify the changed light by name. Mesh counts must stay
positive and stable through motion, unrelated deletion and reconnect.
The staged sender does not deform the cube. Counts do not establish topology,
UV2, material color or rendered appearance.

Unity edit-mode previews intentionally leave runtime groups inactive. The
scratch probe records beforePersist, then calls PersistVolumeGroups and reads
the active flags. This changes only the disposable scene and does not prove
save/reopen behavior. Godot records installed group flags and Blender reads
object metadata. Unreal records counts of colored and gray preview actors,
not individual IDs. Inspect these limitations before making gameplay claims.

### Deletion evidence

With --wire, source states identify the surviving asset and the owner to delete
by distinct positive decimal IDs. Each receiver must show exactly one integer
delete ID matching that owner after the deleted checkpoint, on its final session.
Keep the driver run directory beside wire and gallery. Receiver logs indexing
native files require the original driver inputs even if audit.json is missing.
Verification and qualification rerun audit_driver.audit with strict receipts,
compare run/<scene>/ids to the source and check any retained audit.json against
the fresh result. Keep the original evidence unchanged.
