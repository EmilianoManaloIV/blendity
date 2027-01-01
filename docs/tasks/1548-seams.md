# 1548 Seamless Blockout joins and conversion

Approved private implementation. No PR. R-01 R-06 R-07.

Keep the shape artists see in Blendity when they join Blockouts or convert them to meshes. The original Blockout stays editable and the result meets neighboring rooms without gaps or extra walls.

# Implementation and testing

The Blendity 1.2.7 implementation and test plan divides 32 tasks across eight workstreams. Start independent tests, geometry research, editing tools, history and transfer checks in parallel. This chat coordinates shared code, native tests and delivery.

**First proof.** Convert only Bathroom. Measure the mesh and remaining basement together. Verify the passage from Primary Hallway through Room (4) stays open, surrounding walls stay solid and no surface appears twice.

**Proposed approach.** Keep the hidden source in the shared Blockout calculation. Use the finished surfaces to build the editable mesh and its neighbors. If Blendity cannot reliably identify which faces belong to each side, keep the previous result and show the conflict.

**Delivery.** Verify the linked pair, restoration, Live Link and both Windows editions. Back up and update the local installation only after the checks pass. Use project copies throughout. No PR or publication.

# In scope

- Preserve openings, surfaces, UVs, materials and handles when joining rooms or selected pieces.

- Keep a linked, hidden Blockout when converting to an editable mesh. Preserve its relationship with unconverted neighbors.

- Test Primary Hallway → Room (4) → Bathroom in a copy of Sample Residence. Check the passage and surrounding walls before and after conversion, undo, redo and reopening.

# Shared walls

Blendity coordinates one shared boundary between a converted mesh and its unconverted neighbor. Both remain editable. Each visible surface appears once, and both sides use the same opening.

When Bathroom becomes a mesh, Room (4) keeps its Blockout handles. The doorway stays open and the hidden Bathroom source contributes to the cut without drawing a second wall.

# Neighbor edits

Newly converted meshes start in **Smart** mode. Artists can switch each mesh independently. Changing Bathroom’s mode leaves other objects’ settings alone.

- **Smart** updates untouched boundaries automatically and asks before changing hand-edited geometry.

- **Automatic** updates shared boundaries as neighboring Blockouts change.

- **Manual** keeps the converted mesh as it is until the artist requests a refresh.

# Manual edits at a seam

Blendity detects artist edits automatically. Artists can also lock faces, edges or regions to protect details such as the Bathroom doorframe, its bevels, UVs and materials. If a rebuild conflicts with a lock, highlight the affected area and keep the last seamless state during review.

Preserve compatible edits. If an update would alter hand-edited geometry, show the current and proposed surfaces together in a preview. Highlight the affected edges.

Keep the entire proposed edit in preview while approval is pending. Both sides of the doorway stay in their last seamless state. **Apply** updates both sides together. **Cancel** discards the proposal and leaves the original surfaces and manual edits intact.

For example, widen Primary Hallway after beveling the Bathroom doorway. Check that the preview shows what happens to the bevel, that the passage stays open and that cancel preserves the original bevel.

# Proposed Live Link check

During review, verify that Unity still shows the last approved doorway, even after reconnecting. Cancel should send no geometry change. After approval, check that both sides update without extra walls or duplicate objects.

# Seam diagnostics

New projects start in **Adaptive** mode. Each project controls when Blendity checks for gaps, overlapping faces and blocked openings. Changing this setting leaves each mesh’s sync mode, manual locks and conflict review in place.

- **Adaptive** runs lightweight checks during editing and a full check before applying, converting or exporting. Artists can also start a scan at any time.

- **Continuous** checks affected geometry throughout editing. This may slow down work on complex scenes.

- **Manual** runs seam checks only when the artist requests a scan.

# Geometry history

New projects start with **automatic backups and manual checkpoints**. Each project can change this setting. Each version saves the original Blockout and its linked mesh together, including their shapes, openings, UVs, material assignments and custom mesh edits.

- **Automatic backups and manual checkpoints** save a version before significant geometry changes and let artists name milestones.

- **Automatic backups only** keep a rolling history without requiring an artist to create checkpoints.

- **Manual checkpoints only** save a version when an artist requests one.

## Smart restoration with visual preview

Preview the saved Blockout and mesh against the current neighboring rooms. Preserve newer edits to those rooms, fit shared boundaries where possible and highlight any remaining conflicts or affected locks. Keep the last seamless state until the artist approves. Apply both sides together or cancel without changing either side.

Test by saving Bathroom, widening Primary Hallway and restoring Bathroom. Check that the hallway keeps its new width, the passage through Room (4) stays open and the preview flags any change to a protected doorframe.

# Blendity 1.2.7 delivery sequence

The first proof is a playable opening. On an isolated copy of Sample Residence, convert Bathroom alone while Room (4) and Primary Hallway remain editable Blockouts. If the visible wall or the collision closes the passage, fix that before expanding the conversion path.

# Parallel assignments

This chat coordinates the work. After implementation approval, write the task spec first. Give each independent assignment a separate worker chat as capacity allows. Use the label “Blendity 1.2.7 · A1 · Baseline” with the relevant ID and title. Keep one writer per shared file. Use isolated worktrees and disposable projects.

Start A1, B1, C1, D1, E1, F1, G1 and H1 together where resources permit. Prioritize A1, B1 and C1. Each first task can use small fixtures. Start later tasks once their listed inputs arrive. Reserve native editor, GPU and build slots through this hub.

Keep a shared index of task ID, owner, input revision, files, dependencies, evidence and unresolved issues. Send each result directly to its consumers. Each task includes its tests and fixes. Record unavailable tests separately from passes.

# A · Reproduce and measure

**A1 · Baseline.** Copy both projects and isolate pairing, preferences and outputs. Record hashes and the source layout. Confirm the three room IDs and opening locations from the copy. Never hard-code project IDs into Blendity.

**A2 · Reference measurements.** After A1, export the untouched basement. Sample the passage at several heights, across its width and in both directions. Probe the surrounding walls as controls. Deliberately fill a test doorway to prove the checks catch it.

**A3 · Reproduce conversion.** After A1, compare Ctrl+J, converting Bathroom alone, converting the joined pair and switching representations. Record the first step that changes the surface for each path. Repeat on a small shareable fixture.

**A4 · Independent comparison.** After A2–A3, compare world-space triangles, winding, normals, UV channels, material assignments and surface coverage regardless of object or vertex order. Fail on missing or double faces. Keep exact buffer comparisons when ordering is unchanged.

# B · Preserve evaluated geometry

**B1 · Trace surface ownership.** Follow source piece and face-side data in blockout.h, blockout_sections.cpp and blockout_extract.cpp. Check that every shared surface, trim and cut can be attributed after evaluation. Identify ambiguous cases with a fixture.

**B2 · Map the shared surface.** After B1 and A4, evaluate affected neighbors together before separating any visible output. Map each visible face to one output and keep its source references. Use A4 to verify that the combined outputs match the original.

**B3 · Retain the join.** After B2, keep the current sibling-room grouping and operation order in blockout_review.cpp. Cover nested pieces, reversed selection, shared cutters, unequal walls and rotated or mirrored parents. Preserve handles and neighboring geometry. Keep explicit shape-changing combine tools available.

**B4 · Guard ambiguous joins.** After B3, test cases where reordering, partial contacts or a changed cut makes attribution uncertain. Show the affected pieces and keep the previous geometry if the result cannot be verified. Confirm no partial hierarchy or undo entry remains.

# C · Linked conversion

**C1 · Trace representation switches.** Map the current Individual Shape and Finished Geometry paths, blockout_pair.cpp visibility and the rebuild review in blockout_conversion.cpp. Verify which paths disable a piece that its neighbors still need.

**C2 · Keep the source active for geometry.** After B2 and C1, separate the source’s role in calculating openings from its visibility. Keep its editable settings and stable link. Check that it draws, exports and collides only through the intended visible result.

**C3 · Convert the selected surface.** After C2 and A4, make the shape-preserving path available for one piece, joined rooms and whole owners. Preview exactly which faces move to the mesh. Verify the Bathroom-only case before moving on to groups. Keep unrelated lights, children, materials and cutters in place.

**C4 · Round trip.** After H2 and B3, alternate between source and mesh, move a handle, undo, redo, save and reopen. Test legacy links, duplicates, missing partners and reparenting. Require one visible output and no unapproved replacement of manual edits.

# D · Sync and edit protection

**D1 · Change tracking.** Use test pairs to distinguish artist edits from regenerated geometry. Track topology, positions, UVs and material changes. Test a hand-beveled frame and an untouched neighboring wall.

**D2 · Locks.** After B1 and D1, persist face, edge and region locks. Verify locks survive reordering, reopening and undo. If a lock cannot be matched after a topology change, require review.

**D3 · Per-object sync.** After C2 and D1, implement Smart by default, Automatic and Manual. Test mixed settings on adjoining objects. Manual waits for refresh. Automatic follows compatible changes. Every mode respects locks and unresolved conflicts.

**D4 · Apply together.** After D2–D3 and C3, stage both sides on a private copy. Check the input revision again at approval. Apply as one undoable edit. Test cancel, stale preview, failed rebuild and repeated approval. No partial update may reach the scene or Live Link.

# E · Diagnostics and artist controls

**E1 · Detection fixtures.** Build small cases with a gap, duplicate face, unintended partition, closed passage and intentional wall. Verify each issue has a location and a control case that stays clear.

**E2 · Schedule checks.** After E1 and B2, add project choices for Adaptive, Continuous and Manual. Adaptive checks affected areas during editing and runs full checks before apply, conversion and export. Cancel stale scans and verify manual mode still enforces edit protection.

**E3 · Make controls reachable.** After C1 and D1, place join, conversion and preview actions in the Blockout submenu and Ctrl+J flow. Put sync on the linked object, locks in mesh editing and project defaults in Preferences. Check keyboard access, compact windows and clear disabled-action explanations.

**E4 · Visual review.** After E2–E3 and D4, show the current and proposed surfaces, affected objects and protected edges with text as well as color. Verify the artist can locate a conflict, approve or cancel and return to the selection. Keep the overlay quiet when no issue needs attention.

# F · History and restoration

**F1 · Version contents.** Define a paired snapshot with the source, editable mesh, link IDs, materials, UVs, locks, sync mode and shared boundary information. Verify it can be read without modifying the open scene.

**F2 · Project history settings.** After F1, implement automatic backups plus named checkpoints by default, automatic only and manual only. Check saves before significant changes, failed writes, restart and project isolation. Keep the last good version if writing fails.

**F3 · Smart restore.** After F2, B2 and D4, preview a saved pair against current neighbors. Reconcile compatible edges, highlight conflicts and preserve newer changes outside the restoration. Test missing assets and a broken link without overwriting the scene.

**F4 · Restoration acceptance.** After F3 and E4, checkpoint Bathroom, widen the hallway and restore. Verify width, opening, bevel, locks and material assignments. Exercise cancel, approval, undo and reload. Confirm the unaffected rooms keep their current versions.

# G · Export and Live Link

**G1 · Inventory outputs.** Trace manual export, collision generation and Live Link selection for hidden sources and linked meshes. Record how each adapter identifies a placement. Build a fixture that catches both a duplicate and a missing surface.

**G2 · Publish approved geometry.** After G1, H2 and D4, send only the last approved state during preview. Preserve placement identity and skip unchanged writes. Test interrupted transfer, reconnect, cancel, approval, deletion and restore. Verify no transient half-wall appears.

**G3 · Unity and Sample Residence.** After G2 and A4, test on the paired copies. Inspect actual renderer geometry, material slots, UVs, GUIDs and enabled collider components. Traverse the opening both ways, verify the walls still block movement and check a second reconnect for duplicate objects or writes.

**G4 · Other adapters.** After G2, run separate Unreal, Godot and Blender checks in parallel. Compare received geometry, materials and stable object counts. Check collision where supported. Report each native result separately from protocol-only evidence.

# H · Integration and delivery

**H1 · Compatibility baseline.** Inventory the installed Full and Lite builds, bundled bridges, the later Unity naming fix and local extras. Define rollback and source matching checks. Check an older project without writing back to it.

**H2 · First integrated proof.** After A4, B2 and C3, run the Bathroom-only case against the joined build. Compare the selected mesh and remaining basement together. Stop expansion if either side has a hole, extra wall, duplicate surface or changed UVs.

**H3 · Final review.** After B4, C4, D4, E4, F4, G3–G4 and H2, independently review the integrated changes. Rerun affected tests and verify all three room workflows on the same revision. Fix regressions and distinguish pre-existing limitations from new failures.

**H4 · Local delivery.** After H1 and H3, build Full and Lite in parallel where safe. Verify Hub and direct launch, package contents and the room workflow on staged copies. Back up the local distribution, preserve custom files and repeat installed checks. Roll back on failure. Confirm original project hashes. No PR, public release or original game-project changes.