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
