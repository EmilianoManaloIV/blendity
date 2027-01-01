# 1554 Keep joined pieces under their Blockout
- **Status:** approved
- **Authorization:** owner approved all 25 tasks and verified local deployment. No PR.
- **Basis:** 1.2.7 bff2812e, ADR 0244. Private scratch. Never touch original scenes.
## Ownership and contracts
Hub owns blockout_review.cpp routing and integration, shared headers, builds and user installation. A owns src/editor/blockout_join_inplace.h (inline definitions included by review.cpp), tests/test_blockout_join_selection.cpp. B owns src/editor/blockout_join_guard.h and tests/test_blockout_intersections.cpp. C owns src/editor/blockout_repair.h and tests/test_blockout_sections.cpp. D hub owns UI, lessons and review tests. Independent tests/review after integration.
## Acceptance and verification
# Blendity 1.2.7 implementation plan

25 tasks. Start with the two stair-base arrangements on scratch copies. The hub coordinates shared files, builds and final checks. No PR or release is included.

## 1–4 · Shared decisions and test scenes

1. Record the approved scope, task specs, ownership and dependencies. Confirm the source matches the installed 1.2.7 build before editing.

2. Capture both stair-base arrangements, the detached join and a working room pair. Keep private project data out of repository fixtures. Record parent IDs, piece order, world transforms, surfaces, materials and openings.

3. Define one preview result for all entry points. Include the owning Blockout, selected roots, affected children, cuts, proposed parent, pivot, conflicts and scene revision. An intervening edit invalidates the preview.

4. Trace Ctrl+J and each Blockout Tools join option to the shared check. Reject pieces from different owners before any edit. Keep ordinary mesh joining unchanged.

## 5–21 · Four parallel workstreams

Start the fixture work alongside the source audit. After task 3, each workstream can use the shared preview format independently. Run a connected Ctrl+J test as soon as selection, grouping and the menu work together. The hub owns shared headers and editor dispatch. Within each workstream, implement, test independently and review in order.

**A · Selection and hierarchy**

Own blockout_selection.cpp, blockout_join.cpp and test_blockout_join_selection.cpp.

5. Resolve each piece to the Blockout that builds it. Distinguish nested pieces from a second Blockout under the same scene parent.

6. Count a selected parent and its descendants once. Keep selected subtrees intact. Show affected unselected dependents before moving anything.

7. Reuse an ordinary collapsible group under the nearest safe common parent. Keep existing piece IDs and handles. Add no second Blockout, mesh renderer or exported duplicate. Preserve relative ordering among untouched siblings.

8. Center the joined group’s origin on the combined volume of the selected pieces only. Keep the existing bounding box center default and pivot options. Show the pivot in the preview. Exclude unselected neighbors and count each selected piece once.

9. Compensate child transforms so centering the origin keeps all geometry in place. Test off-center groups, rotated, mirrored and scaled parents, undo, redo and reopening. Refuse unsafe transforms.

**B · Geometry and cut preservation**

Own blockout_object.cpp, blockout_intersections.cpp, a dedicated comparison helper and test_blockout_intersections.cpp.

10. Evaluate a candidate on a copy with the original Blockout and neighboring pieces present. Preserve the order of additive and subtractive operations.

11. Compare world surfaces, openings, shared walls, seams, normals, UV channels, material slots and face assignments. Allow only documented numerical tolerance. Check untouched neighbors too.

12. Try an order that preserves the original result. Flag changed cuts, duplicated faces and affected neighbors. If no safe arrangement exists, keep the last valid scene and explain the conflict.

13. Cover every registered piece type and representative mixed selections. Include boxes, rooms, stairs, ramps, curved shapes, doors, windows and cutters. Check nested, nonconsecutive and degenerate selections.

**C · Repair older joins**

Own blockout_sections.cpp, dedicated repair logic and test_blockout_sections.cpp.

14. Identify likely detached joins from saved sections and surviving piece IDs. Exclude healthy groups and avoid assuming that a similar name proves ownership.

15. Rank valid parents using available history and matching IDs. Treat names and proximity as hints. Explain uncertainty and allow manual selection. Leave the choice blank if no destination is credible.

16. Build a repair preview that accounts for edits since joining. Compare the current and proposed trees, geometry, cuts and references. Recompute after destination changes. Block cycles and unresolved data loss.

17. Apply only after approval as one undoable edit. Remove generated wrappers only when their contents and references are accounted for. Test cancel, undo, redo, reopen and a second scan that offers no duplicate repair.

**D · Blockout Tools and interaction**

Own blockout_review.cpp, blockout_preview_view.cpp, blockout_editor.cpp, lessons.cpp and test_blockout_review.cpp.

18. Route Ctrl+J and the Blockout submenu through the same check. Make the room-style group the default for all supported pieces. Keep alternate operations explicit and enforce the same owner rule.

19. Show a compact hierarchy preview and highlight affected geometry. Name conflicting owners and pieces. Keep invalid actions disabled and show how to correct the selection.

20. Surface repair suggestions in Blockout Tools with a destination picker, preview, Apply and Cancel. Never change a scene merely because it opened. Keep the existing Inspector workflow intact.

21. Exercise keyboard and mouse input with both keymaps, default settings and a narrow panel. Verify selection, expand and collapse, individual handles and the Learn entry.

## 22–25 · Integration and verification

22. Combine the reviewed changes. Use the hub’s editor dispatch and shared headers to wire one undo step, preview validation and save/load. Run the nested and sibling stair-base cases first. Verify that moving the group moves each cube exactly once and leaves Stairs untouched.

23. Run affected and editor tests on Windows and Linux, the matching Blockout stress checks, coverage and documentation checks. Compare invalid geometry and overlap counts with the baseline. Fix failures and rerun affected checks.

24. Verify a copied Sample Residence project end to end. Check joins, repair, undo and reopen. In Unity, verify that the existing owner updates on save, no duplicate mesh appears, and an unchanged save sends no geometry. Keep original scenes untouched.

25. Independently review the combined revision. Verify Full and Lite build inputs, launch, save and reopen on scratch projects. Back up and update the local installation only after verification. Record results, rollback location and any unverified cases.

# Acceptance examples

- **Nested pair** — Workshop Blockout → Joined Stair Base → Stair Base → Base. The original parent and child remain linked.

- **Sibling pair** — Workshop Blockout → Joined Stair Base contains both cubes as siblings. Stairs stays under Workshop Blockout.

- **Different owners** — Ctrl+J identifies both owners. No new group, partial join, undo entry or Live Link update occurs.

- **Old detached join** — Preview suggests a destination and shows consequences. Cancel leaves everything unchanged. An approved repair survives reopening and can be undone.

# Origin check

Join Stair Base and Base. The pivot should sit halfway between the outermost bounds of those two cubes on each axis. Moving an unselected room farther away before joining must give the same pivot. Joining must leave both cubes in place.
