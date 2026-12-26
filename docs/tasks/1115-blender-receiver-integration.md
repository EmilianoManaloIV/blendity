# 1115 Blender receiver integration

- **Status** approved for dispatch
- **Authorization** owner 1.2.5 plan, Hub dispatch on 439a18a3
- **Requirements** R-05, R-06, R-10, R-11 preserve receiver routes for rendering, assets, camera effects and GI. Q-03 through Q-06 cover tests, bounded work and undo safety.
- **Decisions** ADR 0134, 0123 and 1063 protocol contract
- **Implementation** implementer
- **PR** Hub owns integration

## Goal
Resume a live mirror safely after Edit Mode and isolate Blender scenes across reconnects.

## Scope
Negotiate installed handlers, validate session and chunk delivery, protect local collections and defer application. Feature conversion and packaging belong to adjacent tasks.

## Likely files
Blender add-on __init__.py, discovery.py, stream.py, apply.py and tools/ll125/tests/1115.

## Acceptance criteria
1. Old senders work. Reject wrong sessions and corrupt transfers.
2. Queue in wire order during editing and resume in Object Mode without changing unrelated selection.
3. Reconnect and reopen reuse owned content only. Undo and file change invalidate stale handles.

## Tests and checks to run
Python protocol and simulated scene checks. Hub runs two files with reconnect mid-edit, undo, reload, live senders, stress and CI.

## Risks and edge cases
Shared datablocks, linked scenes, duplicate names, stale undo pointers, missing optional modules and partial records.

## Documentation to update
changelog.d/1115-blender-receiver-integration.md

## Outcome
Thirteen Python CPU checks passed on Windows, including independent test-engineer replay, mock Edit Mode and undo, shared data and handler isolation. Run py -B -m unittest discover -s tools/ll125/tests/1115 -v. The legacy fixture decoded 70 messages with no remainder. Hub runs blender_probe.py in an isolated background editor and verifies real undo, live traffic, joined modules, performance and CI. No outbound proposals over the one-way connection.

## Joined acceptance on 48a814e1
Hub approved the Blender bridge, smoke_test.py and receiver tests for 1115 through 1122. Run factory-startup background Blender with CPU only and isolated scratch. Verify real mesh and material hooks, session lighting, UV2, preview and bake isolation, capture, return proposals, volume metadata and file lifecycle. Fix failures and document outstanding interactive, GPU, live sender and packaging checks. Keep local files and selection intact. No installation or publishing.

### Joined result
69 CPU tests passed using Blender's Python. Blender 5.2.2 LTS background checks passed for legacy replay (70 messages, 23 objects), socket reconnect, two files, mesh, light and volume persistence, CPU material tile, native bake and reopen, and CPU capture. The new tools/ll125/tests/1115/joined_probe.py exercises loopback negotiation after legacy sync, probe retirement, local proposal generation, volume exposure, distinct surface and lightmap captures, rollback on frame mismatch, native undo and a fresh connection. Run with -b --factory-startup --python-exit-code 1 -P. Pass -- --cpu-only to the 1117 and 1120 render probes when GPU work is excluded.

Independent tester verified the receiver and photometry suites and grant invalidation. Independent reviewer approved the joined diff. EEVEE rendering, interactive cancellation, live native sender and reverse delivery, multi-engine performance, packaging and platform checks remain Hub gates.

## Joined wire follow-up
Hub requests interoperability with j1071 and j1130. Preserve plural materials and accept the singular extension alias only with matching feature and binding. Verify canonical sender fields and reject conflicts. Provide bounded receipts for confirmed imports and explicit opt-in return edits where supported. No automatic write grant. Test CPU loopback and malformed, stale, partial and reconnect cases. Coordinated live gallery remains with Hub.

### Wire verification
The follow-up supersedes the earlier one-way connection limitation for negotiated peers. Both material spellings stage validated previews. The receiver queues bounded positive or negative receipts after handling lighting and material messages. Propose Transform sends only the selected bound object on explicit request. Sender approval and live interoperability remain separate gates.
75 CPU tests passed, plus Blender 5.2.2 background loopback and legacy smoke. Both Blender profiles passed the 1131 preflight with packed HDR color preview and isolated Cycles staging. Directional pages, masks, stale bindings and missing UVs were refused. No EEVEE rendering or automatic atlas import.

## Bulk integration follow-up
Hub approved extending 6c0cf895 for assets and atlas on sender 1d61cbe49. Reuse stream framing, mesh assets, surface translation and lightmaps. Match outer key, revision and binding to inner; check CRC and reject gaps, stale owners, ambiguous identities, bad geometry or UV2. Stage complete transactions before applying on owned receiver data. Preserve local overrides and native bake data, cancel incomplete transfers on history/load/disconnect and retire only unreferenced managed resources. Receipt means committed receiver state. Test negative, replacement, shared-resource, undo and partial cases in isolated CPU fixtures and Blender background. Advertise only tested routes. No GPU, publication or installation.
Preserve polygon material indices on main mesh and LOD slot reassignment. Hub eb26d9655 1138 background write/read both passed on Blender 5.2.2. Both panels retained [0,1] in baseline, edit and reopened measurements.

### Bulk verification
Blender 5.2.2 CPU background passed tools/ll125/tests/1115/bulk_probe.py -- PANEL_GLTF FRESH.blend and -- reopen FRESH.blend using the 1138 panel.glb. The probe uses a synthetic sender with real framed binary data and real Blender object creation. Both preview collections are hidden by default and excluded from rendering and snapshot export. Inspect them in the Outliner. The source mesh, slots and lighting remain unchanged. Atlas previews use emission for isolated inspection. Direction and mask support are not advertised.

The sender owns the opaque evaluated geometry and lighting signatures. Locally validate current triangle identity, corner positions, placement hash, same-revision UVs, lighting changes, generation and binding. Transform rounding can cause conservative rejection. Bulk previews are session-local, with offline inspection available if saved before disconnect. The local CPU suite passed 80 checks. Live native sender, large-transfer latency, GPU renderer comparison and packaging remain Hub checks.

## Environment interoperability on db998174b
Hub approves diagnosing all2 environment receipts and correcting confirmed Blender receiver errors. Compare the captured inputs and native logs across receivers. Replay both Blender connections per case in an isolated factory-startup process. Verify actual managed world settings before a positive acknowledgement. Keep unsupported data and local overrides rejected. No renderer or installation changes.

### Gradient preview verification
The receiver offers environment=1 alongside lights=1. A mode 0 environment needs the legacy managed gradient world, zero rotation, asset "0", unit reflection intensity and no sun disc or horizon band. The graph uses the square-root sky and ground factors from src/render/gpu_raster.cpp radiance. Check stored ramp colors and strength before acknowledging. Changing the managed graph protects it against subsequent updates. Unsupported environment modes remain on the legacy path with rejected extension receipts. HDRI updates require an independently resolved and marked image.

Run Blender with -b --factory-startup --disable-autoexec -t 2 --python-exit-code 1 -P tools/ll125/tests/1118/environment_replay.py -- DRIVER_ROOT using the original db998174b all2 capture. The replay reads the original world, binding and environment records for both connections in ten cases. Blender 5.2.2 passed all 20, including negative checks and original-world restoration. Loopback tests cover capability advertisement. A live sender rerun and rendered comparisons remain separate gates.
