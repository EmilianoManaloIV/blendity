# 1552. Blockout sync, pivots and prompt removal

- **Status:** in review (private installation only)
- **Authorization:** owner approved all 30 tasks, local verification and installation. No PR.
- **Requirements:** R-01, R-06, R-07
- **Decisions:** ADR 0244
- **PR:** withheld by owner
- **Basis:** 6d226bc07975d962acfeb8318811322eb0fd0251 private source snapshot. Workstream A and E integration at trial, B/C/D in D:/m1552/B,C,D. Each worker owns only its source/test files. Hub combines and runs builds. Do not touch original projects. E owns shared editor.cpp, editor_commands.cpp, lessons.cpp, test_main.cpp.

## Goal and scope
Save an editable Blockout in Blendity and see the new shape on the existing Unity object. Center joined Blockouts without moving their geometry. Remove AI prompt tools while keeping crash reports available.

# In scope

- **All edits to unbaked Blockouts.** The owner reports that Unity keeps displaying the old shape after every type of Blockout edit. Reconnecting alone leaves it stale. Deleting only the mesh asset in Unity’s Project window and reconnecting restores the saved shape. Update the existing mesh on scene save without conversion, deletion or reconnection. Preserve the GameObject, asset GUID, references and intentional Unity edits.

- **Center the joined Blockout’s root by default.** Use the midpoint of its bounding box on all three axes. Offer a volume center option when joining. Preserve cuts, handles, UVs and materials. Keep geometry and colliders in their original world positions.

- Remove the AI prompt window, shortcut and context menu actions.

- Keep the immediate crash dialog, Hub and editor report history, privacy controls and Copy report action. Preserve existing reports.

# Verification approach

Use disposable copies of the open Sample Residence projects in Blendity and Unity 2022.3.22f1. Both editors showed unsaved changes during planning. Leave the originals untouched. Compare a normal save, reconnecting with the mesh intact and reconnecting after deleting only the copied mesh asset.

Blendity’s `Editor::prepare_scene_save` waits for Blockout rebuilds before taking its snapshot. Reconnecting normally reuses the saved scene. Compare saves made immediately after an edit and after the rebuild finishes. Trace the same saved shape through the outgoing data, Unity’s stored vertices and triangles, and the visible Scene and Game views.

Four Unity scripts in the open project matched the local 1.2.7 source by file hash during planning. These were LiveLinkWorld.cs, LiveLinkApplier.cs, LiveLinkManagedMeshes.cs and MeshRepair.cs. This check does not establish which code Unity loaded.

Unity’s LiveLinkWorld.cs updates existing mesh assets in place. Its StoreMesh method warns that Unity can keep drawing an old vertex buffer even when the stored data has changed. MeshRepair.cs rebuilds missing assets through a separate path. Check for stale rendering and rejected updates before choosing a fix.

Move and resize rooms and walls, edit doors, windows and cuts, add and remove pieces, and join Blockouts. Include a resize that keeps the vertex count and a cut that changes the triangle layout. Check with and without baked lighting and a second UV channel. After each save, verify the visible result and reopen the scene to confirm it persists. An unchanged save should send no redundant mesh update.

For a join, verify that the new root replaces the old renderers without moving visible surfaces. Check both pivot options, undo and redo, and the next edit to the joined object. The next save should update the same Unity asset.

Test prompt removal and crash reports separately. They currently share the editor window code and some tests.

# Implementation and testing plan

Run 30 tasks across five workstreams. Start A, B, C and D together after E1 records the starting revision and assigns files. Keep the first Unity reproduction on the unchanged build. Use the evidence from A and B to decide which code needs a fix.

## A · Blendity saves and outgoing geometry

A1. Capture an editable room with an existing Unity mesh. Record the object ID, transform, bounds, vertex positions, triangles and material slots before the edit.

A2. Move a wall without changing the vertex count. Then add a doorway that changes the triangle layout. Repeat each with an immediate save and a save after the rebuild.

A3. Compare the viewport result, saved snapshot and reopened scene. Account for coordinate conversion and vertex reordering when comparing surfaces.

A4. Follow each saved revision through change detection, encoding and delivery. Give B the object ID, revision, geometry and message order for the same edit.

A5. Correct any confirmed missed changes or stale snapshots. If the sender is correct, keep its behavior and add a regression test.

A6. Test successive saves, undo, redo, failed writes, autosave settings and reconnect. Unchanged saves send no redundant mesh. Failed saves and unsaved edits stay local.

## B · Unity mesh updates

B1. Confirm the Unity package actually loaded by the copied project. Record the visible renderer, mesh asset path, GUID, references, UV channels, lightmap state and existing overrides.

B2. Reproduce the issue with the mesh already rendered. Compare save alone, reconnect alone and deletion of only the copied Project asset followed by reconnect. Keep the Hierarchy object in place.

B3. Match A’s data to Unity’s incoming geometry, ownership decision, stored vertices and indices, renderer binding and visible frame. Identify the first disagreement.

B4. Repair the confirmed failure. If Unity has current data but shows an old surface, refresh the rendered geometry in place. If ownership checks reject valid changes, correct that decision while protecting genuine local edits.

B5. Verify stable object identity, asset GUID, material slots, UVs and valid lighting data. Check generated colliders follow the updated mesh and separately assigned collision meshes stay local.

B6. Repeat all reported operations in Scene and Game views and after reopening. Confirm no duplicate objects, silent conflicts or unnecessary asset writes. Retest missing asset recovery separately.

## C · Joined Blockout pivots

C1. Trace Ctrl+J and each join mode. Identify which operations create a new root, reuse a root or organize pieces under an existing parent. Keep unrelated siblings fixed.

C2. Compute the default midpoint from the final visible geometry on all three axes. Exclude hidden helpers and subtractive cutters from the bounds.

C3. Offer Bounding Box Center and Volume Center in the Blockout join preview. For volume centering, use the combined occupied volume without counting overlaps twice. Explain when open geometry prevents a reliable result and offer bounding box center.

C4. Move the root and compensate its children or local mesh coordinates in the same undoable operation. Preserve world geometry, editable sections and handles. Refuse invalid transforms before changing the scene.

C5. Test asymmetric rooms, nested groups, openings, overlapping rooms, mirrored and uneven parent scales, and repeated joins. Compare world surfaces, UVs, materials, seams, colliders and trigger volumes before and after.

C6. Verify both choices through the actual submenu and Ctrl+J at normal and narrow widths. Test undo, redo, save and reopen. Send B the expected root transform and retired object IDs for Unity verification.

## D · Remove AI prompts and preserve reports

D1. Separate prompt-only features from shared report viewing, privacy filtering and clipboard code. Preserve stored reports and settings.

D2. Remove the prompt composer, screenshot attachments, target collection, context actions, dedicated window, keyboard binding, console command and Learn instructions.

D3. Restore normal right-click actions and navigation. Check Hierarchy, Inspector, Scene view, Animation, tabs and both keymap presets. Old shortcut preferences must load safely.

D4. Keep the crash monitor, immediate dialog, next-launch alert, Hub and editor history, Copy report, redaction, pins, retention settings and operation limits.

D5. Split shared tests before removing prompt-only tests. Verify a previously pinned report remains readable and copied reports omit synthetic private values.

D6. Interrupt isolated saves before and after writing. Verify a single report per incident, no false alert after a clean exit and no changes to unrelated scenes or recovery files.

## E · Integration and local delivery

E1. Freeze the installed 1.2.7 source tree `6d226bc0` and compare it with current local edits. Check worktrees, shared files and build slots. Write numbered specs, record authorization and document architectural decisions before coding.

E2. Create separate scratch projects, preferences and trash. Keep original Sample Residence scenes, unsaved work and installed project packages untouched during testing. Pair only the disposable projects.

E3. Run the first connected test early. Record the first mismatch and share a reproducible case. Keep the investigation open if only a synthetic example passes.

E4. Integrate reviewed changes on one revision. Rerun all affected groups, editor interactions, geometry stress, coverage and documentation checks. Exercise Windows and Linux, and state any unavailable native evidence.

E5. Verify Full and Lite with the matching Unity package on a fresh copy. Repeat the original failure without deleting anything. Include a joined room, a later edit, a clean reconnect, failed Save As and the crash-report checks.

E6. After verification, back up and update the local Windows installation and bundled bridge. Update the active Unity package only after confirming its version, preserving local changes and ensuring a script reload is safe. Recheck the installed files and keep a rollback path. No PR or public release.

# File ownership and parallel work

| Owner | Source and tests | Handoff |
|---|---|---|
| A | `src/editor/livelink.cpp`, `livelink_window.cpp`, `saved_link.h`, `artist126/mesh/a126_mesh_updates.*`, `blockout_editor.cpp`, `tests/test_livelink.cpp` | Share saved geometry and message evidence with B. |
| B | Unity package `Editor/LiveLink*.cs`, `MeshIdentity.cs`, `MeshRepair.cs`, `Tests/Editor/ManagedMeshTests.cs`, `MeshIdentityTests.cs` | Share ownership and rendering evidence with A and E. |
| C | `src/scene/blockout_sections.*`, `blockout_compound.*`, `src/editor/blockout_join.cpp`, `blockout_review.cpp` and their matching Blockout tests | Give B the expected world geometry and identifiers. |
| D | `src/editor/prompt_*`, `report_*`, `hub_shell.*`, `ui.cpp`, `panels.cpp`, `scene_view.cpp`, `keymap.cpp`, `tab_strip.cpp`, `animation_window.cpp`, prompt and report tests | Keep crash coverage in place. Send shared entry points to E. |
| E | `src/editor/editor.*`, `editor_commands.cpp`, `lessons.cpp`, `tests/test_main.cpp`, integration fixtures, stress, packaging and shared documentation | Sequence shared edits, builds, Unity runs and final verification. |

Each workstream owns its numbered specs and changelog fragments. Use separate worktrees for independent edits. Run implementation, independent testing and review in order within each round. Fix failures and repeat the affected checks before combining results.

# Acceptance

On a fresh project copy, a single successful save must update the existing unbaked Blockout in Unity without deleting assets, reconnecting or converting to a mesh. The saved shape must remain correct after reopening. Joining must preserve world geometry and place the pivot as selected. Crash reports must still work with all AI prompt entry points removed.

## Outcome
Private runtime tree 493296ee7422b8c137516c8f55f99ebf4581c0d6 approved by independent review. The original saved Unity GUID was rejected as superseded even though its data and metadata matched. The recovered copy accepted both edits and a quiet save, then reopened with the same GUID. The test host exercises the Lite editor. The native scene used no UV2. The separate rendered wall probe confirmed visible pixels changed alongside the geometry. See C:/blab/p127/1552-verification.md for the platform boundaries and log locations.

Windows final focused suite passed 1517 checks and the immediate-save regression passed nine more. The quick modifier sweep had zero Blockout problems. A legacy stress test dereferenced the prior root after editable joins. Calling its intended destructive merge explicitly gave 36/36 successful merges with zero new overlaps or moved pieces. Unity EditMode passed 83 tests and skipped one external environment replay. Full and Lite launch, crash report, failed write, save, reopen and reconnect checks passed before installation. No publication requested.
