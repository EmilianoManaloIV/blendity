# 1545 Recovery, cuts and project preferences
Approved private local update 1.2.7. R-01, R-06, R-07. No PR or original engine project edits.

Keep existing openings clear when joining Blockouts. Restore missing Unity meshes safely and make Hub sizing and project export defaults easy to adjust.

# In scope

- Preserve existing cuts when joining whole Blockouts or selected pieces. Automatically extend an opening through a shared wall only where needed to keep it clear. Preserve unrelated geometry, UVs, materials and editable handles.

- Reconnect existing Unity meshes and automatically regenerate missing Blendity-owned meshes. Keep the original GUID when possible. If it cannot be recovered, create one replacement with a new GUID and reconnect only verified references on existing GameObjects. Preserve Unity edits and avoid duplicates.

- Correct generated asset names during sync while respecting intentional local renames.

- Replace repeated exceptions with one recovery notice that explains what happened and what to do next.

- Let artists resize and maximize the Hub window and adjust text, icon and control size independently of window dimensions. Adapt the layout to available space, remember window dimensions and interface scale, and offer a reset to defaults.

- Give every supported export category its own project defaults in Preferences. Include textures, lightmaps, normal maps, material maps, meshes, animations, rendered images and HDR environments wherever supported. Share defaults between manual exports and Live Link, with overrides by engine, platform and asset. Ask before a format change would discard important data.

# What to verify

Test both suspected causes. Join individual pieces that share a cutter, then join rooms where a second wall covers a doorway. Verify that the passage stays open at its original width and height, that the unselected pieces keep their cuts and that a nearby wall stays intact. Repeat after editing and reopening.

Test a broken reference to an intact mesh, a missing mesh with surviving metadata and a missing mesh whose metadata is also gone. Verify that shared references reuse one replacement and that repeated syncs leave it intact. Check that artist replacements and uncertain ownership trigger no overwrites.

Check that project actions stay accessible in a small window and at large text sizes. Reopen the Hub on a smaller display, then reset the layout and verify that the editor’s own scale stays unchanged.

Inventory the supported settings for each exporter and destination. Verify that manual exports and Live Link honor the same defaults where applicable. Override one asset on one platform, check that other destinations stay unchanged, then clear the override and verify that the project default returns.

# Implementation and delivery

The 32 implementation and testing tasks cover six parallel workstreams and four shared integration tasks. Start by reproducing the blocked doorway and the missing Unity mesh. Hub sizing, export compatibility and notification design can proceed independently.

The proposed safeguards leave the scene unchanged if a join cannot preserve an opening or if Unity asset ownership is unclear. Show one notice with the affected object and the next action. A confirmed missing Blendity mesh can recover automatically.

Use isolated copies of Sample Residence for the combined test. Verify all four Live Link adapters where export settings apply. After independent review and passing checks, back up and update local Full and Lite installations and bundled bridges. Leave original Unity projects and GitHub unchanged.

This plan covers 32 tasks for a private Blendity 1.2.7 update. The first two checks are whether a doorway stays open after Ctrl+J and whether Unity can recover a deleted mesh on its original GameObject.

# Parallel execution

Start A1, B1, C1, D1, D2, E1, F1 and G1 together as capacity allows. Prioritize D1, A1 and B1. Give independent tasks separate worker chats. This chat coordinates shared files, builds, native editor sessions, evidence and installation.

Use separate worktrees and disposable project copies for concurrent writers. Assign one owner to each shared file, especially LiveLinkWorld.cs, the Blockout review code and Preferences. Record task, owner, input revision, dependencies, test evidence and remaining issues in a shared index. Hand results directly to dependent workers.

The approval covers the plan only until implementation is requested. Once approved, write the task spec before code. Start each dependent task when its inputs are ready. Fix failures in the owning workstream and rerun affected checks before integration.

# A · Unity mesh recovery

**A1 · Reproduce missing meshes.** On a small copied scene, break a MeshFilter reference, remove the mesh while retaining its metadata, then remove both in separate runs. Record the first exception, asset path, GUID, owner, renderer, mesh level and GameObject IDs. Distinguish missing files from temporarily unavailable imports.

**A2 · Reconnect intact assets.** After A1 and B1, resolve a verified asset by GUID even if it moved. Repair the broken reference on the existing GameObject. Confirm that no mesh copy, object or unnecessary asset save appears.

**A3 · Regenerate missing geometry.** After A1 and B1, use a complete, current Blendity source. Preserve the GUID when recoverable. Otherwise create a single replacement, verify its geometry and name, and record its new GUID. Reject stale data, occupied paths and incomplete transfers.

**A4 · Repair dependents together.** After A2, A3 and B2, reconnect confirmed renderers, skinned meshes, mesh colliders and levels of detail to the correct asset. Reuse one replacement for shared references. Leave deleted GameObjects deleted. Check that no duplicate objects or colliders appear.

**A5 · Test interrupted recovery.** After A4, interrupt creation, import and reassignment separately. Restore the last safe bindings or resume the same repair. Retry after an editor restart. Confirm one asset, unchanged GameObject IDs and zero further writes on an unchanged sync.

# B · Ownership and naming

**B1 · Establish ownership.** Trace CheckedMeshSlot and StoreMesh in LiveLinkWorld.cs, CanUpdate in LiveLinkRecovery.cs and the pairing checks in LiveLinkProject.cs. Define evidence for missing, intact, modified, reassigned and uncertain assets. Names alone never establish ownership.

**B2 · Protect local changes.** After B1, compare the last synced state against current mesh data and component bindings. Test an artist replacement, an edited mesh, a deliberate unlink, shared assets and copied projects. Preserve Unity materials, lightmap settings, transforms and unrelated components.

**B3 · Repair generated names.** After B1, use the source GameObject name for the internal mesh. Keep intentional Unity labels, existing asset paths and filenames. Validate newly created assets after Unity imports them. Flag uncertain or competing names for review.

**B4 · Check repeat sync.** After A4 and B3, reconnect and replay unchanged geometry, transforms, materials and renames. Measure actual mesh saves and reimports. A required correction should happen once. A clean replay should produce none.

# C · Recovery notifications

**C1 · Design one incident per failure.** Use sample failures from the three missing-mesh cases. Identify an incident by project, affected asset or owner, and cause. Collect affected objects and technical details without repeatedly logging the same exception.

**C2 · Connect recovery outcomes.** After C1 and B1, distinguish recovered, waiting for source data, uncertain ownership and failed repair. Stop repeated retries while the cause is unchanged. Resume when relevant inputs change or the artist retries. Keep unrelated objects syncing.

**C3 · Show the next action.** After C1, prototype a compact Live Link notice with object name, cause and an appropriate action, such as Retry, Locate asset or Review changes. Show details on demand. Successful automatic recovery should require no input.

**C4 · Verify notification behavior.** After C2, C3 and A5, replay the same failure through repeated polls and reconnects. Require one active notice, a working action and resolution after recovery. A distinct failure must still surface.

# D · Blockout cuts and joins

**D1 · Reproduce lost cuts.** Compare whole Blockouts, nested groups and individual pieces selected with Ctrl+J and the Blockout menu. Test a shared cutter left outside the selection and two walls at a doorway. Record the first stage that changes the opening. If the exact user case cannot be reproduced, report that separately.

**D2 · Measure the result independently.** Capture opening outlines, depth, width, height and world position before joining. Trace through the opening and sample the surrounding wall. Compare unrelated faces, UV corners, normals, material assignments and editable handles. Face counts alone cannot prove that an opening stayed clear.

**D3 · Preserve cut dependencies.** After D1, trace blockout_selection.cpp and blockout_review.cpp. Carry the selected pieces’ evaluated cuts into the join even when the cutter also serves an unselected host. Keep the unselected host intact. Never silently accept a preview that closes an opening.

**D4 · Clear shared walls.** After D1 and D2, use blockout_sections.cpp to extend existing through openings only across the blocking part of an adjoining selected wall. Preserve the opening profile. Protect recesses, unrelated nearby walls and unselected geometry. If the intended boundary is ambiguous, keep the original scene and identify the conflict.

**D5 · Keep later edits predictable.** After D3 and D4, retain section handles, cut scope, undo and redo. Widen a doorway, move its cutter, edit another section and join a third room. Require the same result through Ctrl+J and the menu. Keep explicit alternative combine modes available.

**D6 · Check real geometry.** After D5, test doorways, windows, arches, non-through recesses, rotated and mirrored parents, unequal wall thickness and a nearby third wall. Repeat after save, reopen and Live Link transfer. Check visible geometry and any existing collider across the opening separately.

# E · Resizable Hub

**E1 · Map existing sizing.** Inspect hub_shell.cpp, startup dimensions, operating system scaling and compact navigation. Record clipping and inaccessible controls at small window sizes and large text sizes.

**E2 · Resize and maximize.** After E1, enable normal window resizing and maximize behavior. Adapt navigation, project lists and dialogs so Open, Create and recovery actions stay reachable. Use scrolling when needed.

**E3 · Add Hub scale and reset.** After E1, let artists adjust Hub text, icons and controls independently of the editor. Remember window bounds, maximize state and scale. Restore the window on an available display and provide a reachable reset.

**E4 · Verify usability.** After E2 and E3, test keyboard navigation, long project names, small and maximized windows, display changes and relaunch. Verify that the editor’s scale is unchanged and recovery remains accessible.

# F · Project export preferences

**F1 · Inventory supported exports.** Map each manual exporter and Live Link destination to actual formats and controls. Include textures, lightmaps, normal and material maps, meshes, animations, renders, HDR environments and every other supported category. Record unavailable combinations explicitly.

**F2 · Resolve defaults consistently.** After F1, reuse the existing preference model in export_preferences.cpp. Preserve global, project, engine, asset and platform precedence. Show the effective setting and its origin. Test old projects, new projects, per-platform overrides and reset.

**F3 · Expose settings in Preferences.** After F1, design compact expandable categories with relevant format, resolution, quality, compression, precision and transparency controls. Connect to F2. Distinguish exported files from destination import settings. Hide unsupported controls or explain why they are unavailable.

**F4 · Apply defaults to exports.** After F2, split manual export and Unity, Unreal, Godot and Blender integration by adapter. Use the same resolved settings wherever supported. Preserve explicit overrides. Ask before a change would discard alpha, HDR values or important precision. Cancellation must leave existing files intact.

**F5 · Inspect output files.** After F3 and F4, check actual file signatures, dimensions, decoded values and destination settings. Include transparent and opaque textures, HDR lightmaps and one sample per other supported category. Verify changing a single platform affects only that target and clearing an override restores inheritance.

# G · Hub integration and delivery

**G1 · Prepare isolated verification.** Record the installed baseline and hash original Sample Residence inputs. Use separate Unity and Blendity copies, isolated pairing and separate preferences. Keep the original scenes and embedded Unity package unchanged.

**G2 · Run end to end.** After G1, run A5, B4, C4, D6, E4 and F5 as each becomes ready. On paired copies, join a cut room, export it, delete a generated mesh, reconnect, and verify the same object, open passage, local edits, correct naming and quiet repeat sync. Report native and offline coverage separately.

**G3 · Review and build.** Review each stream independently, fix failures and rerun affected checks. Build Full and Lite from the same integrated revision in parallel where resources permit. Verify packaged Hub startup, direct project opening, Ctrl+J, Preferences and bundled bridge installation on disposable projects.

**G4 · Update the local installation.** After G2 and G3 pass, back up the current blender-main distribution. Preserve custom files, update both editions and bundled bridges, then repeat installed launch and workflow checks. Restore on failure. Confirm original project hashes and report any unverified cases. No PR, merge or publication.
