# 1107: Godot receiver integration

- **Status:** in review
- **Authorization:** owner 1.2.5 plan, Hub 1107
- **Requirements:** R-05, R-06, R-10, R-11 (renderer, assets, filters and GI dispatch), Q-03 through Q-06 (tests, cost, preserve user edits, responsiveness)
- **Decisions:** ADR 0123, 0134 and joined ADR 0211
- **Implementation:** 1107
- **PR:** Hub

## Goal
Keep a complete linked scene through interrupted transfers and negotiate only installed renderer features.

## Scope
Godot client, framing, scene lifecycle and integration hooks. Feature logic, sender and reverse edit undo belong to peers.

## Likely files
Godot link_client.gd, link_stream.gd, link_applier.gd, link_discovery.gd (Hub version assignment) and plugin.gd. Tests under tools/ll125/tests/1107.

## Acceptance criteria
1. Preserve legacy offers and reject mismatched sessions. Clear pending work on reconnect and tab changes.
2. Keep incomplete snapshots out of saved scenes. Retire stale managed nodes on completion and preserve unrelated nodes.
3. Limit per-poll work and buffered data. Report failures.

## Tests and checks to run
Exercise fragmented frames, rejection, cancellation, replacement and packed scene reopen. Hub runs joined Godot, live interruption, offline reopen, timing and CI.

## Risks and edge cases
Late announcement, reused IDs, orphan nodes and expensive individual legacy messages.

## Documentation to update
Changelog fragment 1107.

## Outcome
On base 439a18a3, py tools/ll125/tests/1107/fixture.py accepted 70 frames and one complete sync. The interrupted prefix has zero commits. This checks the captured input independently of Godot. py tools/dev/changelog.py check passed. Independent CPU testing and review prompted legacy material, local child and scene-change fixes. The Hub tracks final review and joined evidence in returns/1107.md.

In an isolated copy of bridges/godot run Godot --headless --path <copy> --script <absolute path to tools/ll125/tests/1107/test.gd>. Engine tests, simultaneous live sync, saving a copy while connected and opening offline, and frame timings remain pending. Snapshots end at sync_end. Legacy meshes may follow. The client limits dispatch to 128 messages or 20 ms between messages, with 4 MiB headers, 64 MiB attachments, 100000 objects and 256 MiB snapshot wire bytes. Single apply and scene commit times need measurement. LL125 chunk transport stays unadvertised. Legacy scene names cannot distinguish same-named projects, and first migration assumes an unmarked prior scene matches.

## Joined integration on 48a814e1
Hub authorized 1107–1114 Godot bridge and specific tests. Exercise joined feature routing, persistent scene replacement, module tests and baseline regressions with native headless Godot only in D:/blab/p125/s1107. Fix failures, preserve legacy behavior and record unsupported sender and renderer gates separately. No GPU, install or publication.

The joined sender now provides explicit transform edit bases. Add manual stage and send actions for current, bound transforms only. Never send automatically. Reject rebuilt nodes, stale bases, altered parents and disconnected history. Keep material and hierarchy proposals local until supported. Verify the proposal and acknowledgment on loopback.

Godot 4.7.2 headless ran the 1107–1114 fixtures. For TCP replay place tools/ll125/tests/1107/joined.gd in an isolated copy of bridges/godot with tests/fixtures/livelink_stream.bin at the same relative location. Run Godot --headless --path <copy> --script res://joined.gd and repeat twice with -- offline. The joined test uses loopback, the recorded 70-message legacy stream and synthetic extension messages. It checks material and light replacement, probe retirement, acknowledgments, explicit transform proposal and rejection, then saves while another snapshot is incomplete. Editor Save As retained the initial 18 objects before the recorded delete. After frame 65 it should retain 17 objects and omit Sphere. Godot logged Windows system-directory and dummy texture errors in the isolated editor. All three headless bake probe profiles preserved native data and reported unavailable lightmapping. Display capture, native baking, packaged execution, live sender interoperability, timing and simultaneous editor checks remain pending.

## Bulk integration after d3e41881
Hub assignment on joined sender 1d61cbe49. Add bounded raw/RLE reassembly and CRC32, session and revision checks, asset creation/reuse/retirement and staged atlas previews using existing modules. Validate owner, geometry, corners and UV2. Preserve native resources, support local Undo and reject interrupted, stale or incompatible transfers without committing them. Acknowledge only after application. Exercise sender-shaped frames, replay, cancellation and save/reopen in the headless sandbox. Gate offers on verified routes. No GPU or installation.

### Bulk result
Run py tools/ll125/tests/1107/bulk_fixture.py <scratch Godot project> and copy tools/ll125/tests/1107/bulk.gd into its root. Run Godot --headless --path <project> --script res://bulk.gd. The fixture generator uses the existing Cube GLB and independent zlib CRC32 and little-endian page, binding and corner encoders. The production client consumes the bytes over loopback.

Godot accepts static linked meshes only. The receiver matches source vertices, triangle positions, placement and confirmed chart identity. It reconstructs a disposable per-corner UV2 mesh for an unshaded color preview. The sender is authoritative for the lighting key and original geometry digest, which depend on source data absent from GLB. Unsupported direction and mask pages, edited surfaces, native lightmap data and ambiguous triangles are declined. Preview removal restores the previous linked resources. Edit Undo holds the connection until a fresh sync. CRC and page decoding use a worker. Corner construction, resource upload, scene commit and Undo run on the main thread and still need large-scene frame measurements. Editor and synthetic TCP evidence are in the Hub return, separate from the coordinated sender run.

### Joined environment follow-up on db998174b

Trace the ten Godot owner-zero refusals against the native logs, driver captures and producer. Support mode 0 with no HDR asset on an owned linked world. Validate linear sky, equator, ground, strength and supported reflection settings. Stage the procedural sky separately, preserve fog, look, local overrides and shared resources, then acknowledge only an applied revision. Keep unsupported modes and missing HDR rejected. Replay captured traffic over loopback headlessly in isolation, verify actual Godot properties and receipts, and exercise malformed, overridden, stale and changed updates. This checks native state, not GPU appearance or simultaneous editor parity.

Copy tools/ll125/tests/1107/{joined,environment}.gd to a scratch Godot project with this addon. Run Godot --headless --path <scratch> --script res://environment.gd -- <driver-wire-directory>. Use the ten per-scene godot-0.bin files from the joined driver. Replay each byte stream through its first environment frame, replacing only the handshake and frame peer IDs with the new client token. Require all ten applied receipts, separate sky resources and matching native gradient colors. Follow with duplicate, malformed, unsupported and locally protected updates, then a changed gradient. Rejected non-HDR revisions remain consumed. Corrections use a newer revision.

Godot 4.7.2 headless rejected all ten on e540f79c and applied all ten with this change. The extension accepts mode 0 with asset "0", zero rotation and reflection intensity 1. Physical sky and flat color still use the legacy world path. HDR needs an available decoded panorama.

### Joined mirrored UV follow-up on 0a5b077c5

Investigate j1138 missing TANGENT and dummy renderer diagnostics separately. Derive a render-only frame from indexed positions, normals and UV0 when usable and TANGENT absent. Preserve transmitted tangent data and its absence, winding, UV seams, sharing, deforms and all comparison thresholds. Test both mirror signs against explicit frames and cover degeneracy. Compare panel.glb and frames.glb offline against native captures. Inspect the material error independently and change product behavior only for a confirmed receiver defect. No engine launches while j1130 holds the slot, no GPU. Record pending native controls.

The missing input produced a normal-derived default on both islands. Build now accumulates U and V derivatives per indexed corner and projects U onto the normal plane. The sign comes from dot(cross(N,T),V). The decoded tangent channel remains empty. Use the 1108 isolated test project with this decoder and mesh_assets.gd. Compare the packed mirrored panel with explicit frames exactly and rotate both via deform. An indeterminate vertex leaves the surface without a derived frame. This does not split shared indices or guarantee MikkTSpace equivalence on arbitrary topology.

CPU verification of both captured GLBs matched all six authored frames exactly. Native verification awaits a headless slot. The two dummy renderer material errors occurred after both sets of captures, including explicit tangents. The harness sets overrides itself. Isolate with a native mesh and no receiver before attributing material lifetime to the addon.
