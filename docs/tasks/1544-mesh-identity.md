# 1544 Preserve evaluated joins and engine mesh identity
Owner approved local 1.2.7. R-01, R-07. No PR. Keep original engine projects untouched.

The hub coordinates six workstreams and 24 tasks. Use separate worker chats and isolated worktrees for independent tasks as capacity allows. Give each shared file one writer. Record dependencies, revision, fixtures, results and outstanding issues in one shared index. Hand results directly to the next worker.

# Parallel launch

Start A1, B1, C1, D1, E1 and F1 together. Start each follow-up as soon as its listed inputs are ready. Use recorded samples to test consumers while producers are still working. Reserve separate project copies, ports and preferences for each native run.

The first combined check joins two rooms and moves one of two identical prefab instances. Compare the rooms before and after and verify that only the moved instance updates. Run this as soon as A2, B2 and C3 are available.

# A · Exact Blockout joins

**A1 · Capture the visible result.** Before joining, record evaluated triangles, world positions, winding, normals, tangents, vertex colors, all UV channels, face materials and texture settings. Include touching rooms, a cut doorway, a dome, stairs, mirrored parents and a modifier stack. Record the current failure or document where it does not reproduce.

**A2 · Assemble one object.** After A1, bring each evaluated surface into the active object’s local space. Preserve seams, overlapping faces, openings and section identity. Avoid welding, remeshing and new cuts during the default join. Verify that each source face maps to exactly one output face.

**A3 · Preserve appearance.** Use A1 samples to test slot remapping, repeated material names, per-face overrides, texture tiling and lightmap UVs. Integrate with A2. Compare face assignments and UVs at each triangle corner, including seams. Check shading under fixed lighting.

**A4 · Reject lossy joins.** After A2 and A3, compare the result against the source in world space. Require exact attributes where copied and document rounding tolerance only for transformed coordinates and directions. If a source cannot be preserved, identify it and leave the selection and scene intact.

# B · Editing and controls

**B1 · Define section ownership.** Record the pieces, handles, modifier inputs, cuts and material overrides belonging to each section. Include nested and partial selections, hidden siblings, shared walls and dependencies outside the selection.

**B2 · Retain editable sections.** With A2 and B1, store editable data inside the joined Blockout. Show one object in the Hierarchy. Keep the original controls reachable from the Blockout submenu and viewport. Verify that moving the joined object moves every section once.

**B3 · Limit later edits.** After B2, rebuild only changed sections and their actual dependents. Widen a doorway, adjust a dome and change one wall material. Check that unrelated surfaces and UVs remain unchanged. Preview edits affecting several sections and honor existing cut overrides.

**B4 · Verify the artist workflow.** After B3 and A4, make the preserving join the default in Ctrl+J and the Blockout submenu. Keep Compound, Smart Combine and Boolean Union explicit. Check selection, cancel, undo, redo, save, reopen, old scenes and mesh-only Ctrl+J in the packaged interface.

# C · Engine objects in Blendity

**C1 · Inventory placements.** For Unity, Unreal, Godot and Blender, map available instance IDs, standalone objects, nested groups, names, transforms, visibility, LODs and renderer IDs. Identify each bridge’s equivalent of a placed prefab. Document any missing data before adapting that bridge.

**C2 · Transfer instance identity.** After C1, work on the four adapters independently. Send the placed root’s stable ID and original name alongside child IDs and transforms. Use the outer placed instance for nested parts. Preserve standalone objects separately. Never merge by display name or shared asset path.

**C3 · Build one reference per placement.** Start with C1 samples and integrate C2. Combine eligible children in the root’s local coordinates exactly once. Use one untextured mesh and GameObject per placement. Exclude scripts, gameplay components, inactive LOD alternatives and Blendity-owned exports. Prevent round trips back to the engine.

**C4 · Reconcile existing references.** After C3, migrate old per-renderer references only when ownership is clear and the new group is complete. Test adding, moving and deleting a child, deleting one repeated instance, interrupted batches, reconnect, restart and older peers. Keep the last valid result during partial transfers. Test confirmed editor deletion separately from unconfirmed script removal.

# D · Names and asset identity

**D1 · Trace existing ownership.** Inventory generated assets, GUIDs, paths, metadata, ownership, LOD bindings and internal names. Include two identical display names, shared mesh assets, a locally renamed object and a legacy mismatch. Record references before any repair.

**D2 · Distinguish artist edits.** After D1, track the source name separately from the last name written to the destination. Preserve a local rename through source changes, reconnect and restart. Use stable IDs to match objects even when their names change.

**D3 · Repair in place.** After D2, correct proven generated mismatches on sync. Keep the internal mesh name aligned with the source GameObject. Preserve filenames, paths, GUIDs, metadata and external references. Leave ambiguous ownership or competing names on one shared asset intact and show the conflict for review.

**D4 · Verify migration.** With D3 and E3, rename Office Ceiling locally to Ceiling Upstairs. Confirm that the local label survives, the mesh remains Office Ceiling and its existing GUID still resolves. Repeat with legacy assets and interrupted repairs. Verify a second sync makes no further changes.

# E · Avoid redundant saves

**E1 · Measure current writes.** Count mesh copies, dirty flags, asset saves, reimports and changed files for initial sync, reconnect, transforms, material edits, renames and geometry edits. Capture a baseline on disposable assets.

**E2 · Compare the final mesh.** After E1, compare the data the destination would actually store. Include topology, vertex streams, UVs, submeshes, skinning, blend shapes and required lightmap changes. Track naming separately. Verify that a UV-only or normal-only edit is detected.

**E3 · Skip unchanged writes.** With E2 and D2, bypass redundant serialization, dirty flags and queued mesh saves. Keep transform, material and reference updates working independently. Allow a single required name repair. Keep authored lighting and required UV updates intact.

**E4 · Enforce write limits.** After E3, require zero mesh asset writes on unchanged repeat syncs, reconnects, transform-only edits and material-only edits with unchanged mesh data. Verify a genuine mesh change updates only affected assets once. Compare write counts and elapsed times against E1.

# F · Integration and local delivery

**F1 · Prepare independent evidence.** Hash both original Sample Residence projects. Create isolated copies and a separate small fixture. Record the expected instance inventory independently of the importer. The earlier 65 renderer references are a baseline. Count the expected grouped objects from placed roots.

**F2 · Run native checks.** Start focused tests on each bridge as its changes land. Use the paired Unity and Blendity copies for a full run after B4, C4, D4 and E4. Join rooms beside imported references, edit one section, sync twice, restart both apps and compare placements, appearance, GUIDs and writes. Verify originals remain unchanged. Report native and offline results separately.

**F3 · Review and package.** Review each completed workstream independently. Fix failures and rerun affected checks. Build Windows Full and Lite from the same integrated revision in parallel where resources permit. Verify both packaged builds, Hub launch, direct opening, Ctrl+J, handles and scene round trips. Record any unavailable native test explicitly.

**F4 · Update locally after verification.** Once the agreed checks pass, back up the blender-main distribution, preserve custom files and update Full, Lite and their bundled bridges. Verify installed launches and repeat the join and reopen checks. Restore the backup on failure. Leave open unsaved work, original engine projects and GitHub untouched.
