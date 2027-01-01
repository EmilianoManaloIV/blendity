# 1542 — Blockout joins and mesh conversion

Owner approved all 24 tasks. Local 1.2.7 only, no PR. In review. R-01, R-07.

Artists should be able to combine or convert Blockout pieces without manually rearranging the Hierarchy. The editor should make it clear which objects will change.

# In scope

- Support individual pieces, groups and nested Blockouts in Compound, Boolean Union and Smart Combine.

- **Smart selection with preview.** Start with the selected pieces. Show related objects and let the artist include dependencies or the entire Blockout before applying a join or conversion.

- Put the actions and named conflicts in the Blockout submenu. Keep Ctrl+J available for joining.

- **Convert individual pieces with a visual preview.** Show both the selected shape and the finished geometry with its dependencies. For a doorway, preview the solid cutter or the wall with the opening. Let the artist choose which becomes the editable mesh before applying.

- **Linked, non-destructive conversion.** Keep the original pieces editable and linked to their meshes. Show one representation at a time and let the artist switch back. Keep unrelated pieces active, including siblings under the same parent.

- **Preview both uses of a converted cutter.** Choose Keep cutting to let mesh edits reshape the opening, or Independent solid to stop cutting the wall. Preview the surrounding geometry as well as the mesh so the artist can see whether an opening will close. Both choices retain the link to the editable source.

- Check related hierarchy dependencies in 1.2.7 and test the visible workflow with default settings. Update the local installation after verification.

# Ctrl+J and the Blockout submenu

Keep standard mesh joining for mesh-only selections. When a selection includes Blockouts or pieces, Ctrl+J opens the same context-sensitive menu as the Blockout submenu. Show visual previews for Compound, Boolean Union and Smart Combine, recommend a suitable mode and explain unavailable choices. For mixed selections, show conversion options and name conflicts before applying.

# Proposed implementation and verification

**First connected test.** Select a room in House A and stairs inside a group in House B. Leave the doorway, lights and colliders unselected. Press Ctrl+J. The menu should name the selected pieces, show how the doorway depends on the room and explain any conflict. Cancel should leave both houses unchanged. Repeat through the Blockout submenu, apply Compound and undo it.

**Why the shared work comes first.** The current selection check rejects partial or nested inputs. Mesh conversion follows a piece to its parent. Simply removing the check could hide unrelated children when an operation hides the parent. Smart Combine also skips pairs that belong to one Blockout. Test those cases separately.

## Parallel work plan

Use this chat as the coordination hub. Assign independent tracks to separate workers as capacity allows. Share selection examples, expected results and test scenes at the start. Keep one owner for shared menu and scene files. Review each handoff against the same source revision.

**A · Selection and dependencies**

1. Resolve each selected piece to its nearest editable Blockout. Expand selected groups into eligible descendants. Count a parent and its selected child once. Preserve selection order and distinguish objects with identical names by their hierarchy paths.

2. Identify shared walls, cutters, linked meshes and children that could move or disappear. Separate selected, suggested, excluded and conflicting objects. Require a choice before expanding the selection.

3. Give every operation the same preview of affected objects. Recheck the scene and selection before applying. Reject stale previews, show what changed and offer a refresh.

**B · Artist controls**

4. Route GameObject → Blockout, the Hierarchy Blockout submenu and Ctrl+J to the same choices. Keep mesh-only joins and existing shortcut bindings working. Leave the Inspector available for editing properties.

5. Show a visual preview for each applicable mode and explain the recommendation. List conflicting paths with reasons, highlight affected objects and offer safe ways to resolve or cancel. Keep the preview available while reviewing multiple contacts.

6. Test the menu and shortcut with actual input, default preferences, a narrow window, scrolling and increased UI scale. Check keyboard navigation, Escape, mixed selections, Edit Mode and Play Mode.

**C · Compound**

7. Group just the approved pieces or Blockouts under an editable result. Retain local editing, existing groups and world placement.

8. Preserve untouched siblings, hidden objects, materials and the effective order of additions and cuts. Flag a change in the remaining source geometry before applying.

9. Test pieces from one owner, multiple owners and nested groups with rotated, mirrored and nonuniformly scaled parents. When a transform cannot be preserved, identify the object and stop safely.

**D · Boolean Union**

10. Build the preview from approved geometry in a common coordinate system. Check invalid inputs and empty results before making scene changes.

11. Publish a valid union as one mesh. Retain recoverable sources and hide only the approved contributions. Do not deactivate a parent that contains unrelated objects.

12. Test successful and failed unions, cancellation and selection changes during processing. Full provides the Boolean backend. In Lite, explain the library requirement and keep supported alternatives available.

**E · Smart Combine**

13. Detect contacts between selected rooms even under the same owner or across nested groups. Compare geometry in a common space and avoid duplicate contacts.

14. Preview keeping both walls, consolidating materials per side, removing the partition or creating a doorway or arch. Preserve prior choices as the artist reviews other walls.

15. Test adjacent and separated rooms, partial overlaps, curved rooms, transformed contacts and ambiguous openings. Name unsupported contacts and preserve the walls until the artist chooses a safe action.

**F · Linked mesh conversion**

16. Offer conversion for one piece, several pieces and entire Blockouts. Preview the individual shape and finished geometry separately. Show every source needed for the finished result.

17. Store reversible links for the approved pieces. Switch representations and restore originals without hiding unrelated children. Keep existing whole-Blockout links readable. Protect manual mesh edits when refreshing a link.

18. For doors, windows and subtractive shapes, preview Keep cutting and Independent solid against the host. Test edited cutters, shared hosts, source removal, save and reopen, and switching back.

**G · Shared safety and integration**

19. Apply each accepted operation as a single undo step. Verify undo, redo, cancel, failed operations and save/reopen preserve hierarchy paths, transforms, visibility, object identity and selection where applicable.

20. Compare material slots, UVs, lightmap assignments, collisions, triggers and nearby lights before and after. Flag invalidated bakes when topology changes. Preserve unrelated lighting and avoid duplicate collision shapes.

21. Check Live Link output for Unity, Unreal, Godot and Blender using disposable scenes. Verify one active representation, stable unaffected identities and clean updates on conversion, undo and removal. Distinguish native receiver tests from offline checks and report unavailable environments.

**H · Independent review and local delivery**

22. Review the combined changes and run targeted editor, Blockout, hierarchy, shortcut, persistence and transfer regressions. Fix failures and rerun affected checks. Retest the first connected example through all supported modes.

23. Build Windows Full and Lite from the same verified revision. Test each packaged edition in isolation, including the correct availability of Boolean Union, migration, spherical tools and reopening a linked scene.

24. Back up the installed distribution, preserve custom files and wait for the editor to close without interrupting unsaved work. Update both editions in blender-main, verify installed launches and the Blockout workflow, and restore the previous installation if verification fails.

## Order and handoffs

**Start together.** A defines the selection rules while B maps shortcuts and menus, C–F prepare geometry cases, G creates disposable regression scenes and H records the installation baseline. Test engineers can prepare expected results independently.

**Connect early.** Once A supplies the shared selection example, wire B and C into the first connected test. Run D, E and F independently against the same examples. G checks each result as it arrives and H reviews completed changes in parallel.

**Finish together.** Integrate the reviewed changes, run the combined checks, then package Full and Lite in parallel within machine limits. Replace the local installation only after verification. Record what passed, what was unavailable and the rollback location.

# Out of scope

Creating a pull request or publishing a release.
