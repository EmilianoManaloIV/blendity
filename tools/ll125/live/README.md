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
