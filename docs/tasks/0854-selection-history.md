# 0854: Object identity, axis targets and Undo context

- **Status:** in review
- **Authorization:** Owner-approved Studio plan, assigned by Hub on eb360a25
- **Requirements:** R-01, R-07, R-08, U-03
- **Decisions:** ADR 0085, ADR 0191, ADR 0192
- **Implementation:** assigned editor worker. Hub handles independent review and joined execution.
- **PR:** [#548](https://github.com/EmilianoManaloIV/blendity/pull/548)

## Goal
Make the current object and camera easy to distinguish, including when names repeat. Show which history receives Undo. Enlarge the three small X, Y and Z interaction areas recorded in 0846 without overlapping nearby fields.

## Scope
- Scene, Game, Hierarchy and History interactions, including keyboard focus, picking and separate image history.
- Include the shared vector field that owns the reported axis handles. Preserve numeric editing, camera navigation and existing selection semantics.
- Exclude changes to scene data formats, rendering and selection algorithms.

## Likely files
- src/editor/panels.cpp, scene_view.cpp, history_window.cpp and ui.cpp. Coordinate shared status and header edits.
- tests/test_hci.cpp and tests/test_editor.cpp.

## Acceptance criteria
1. Overlapping objects with matching names remain distinguishable. Confirm the selected identity in Scene and Hierarchy and preserve navigation.
2. Distinguish same-named cameras in Game. Changing the view must not replace the selection.
3. History identifies the Undo destination and keeps image controls available even when the scene has no steps. Verify independent image and scene Undo.
4. Exercise each enlarged axis and its neighboring numeric control at several scales. Recheck narrow layouts and ensure pointer presses cannot operate both controls.

## Tests and checks to run
- Hub runs the 0854: filter, HCI sweep, editor, input and affected image groups on Windows and Linux, editor stress and CI per ADR 0134.
- Check source audits, fragment and whitespace locally without launching native code.

## Risks and edge cases
- Duplicate names, small windows, remapped shortcuts, keyboard focus away from the pointer, hidden or empty stacks, large font metrics and modal edits.

## Documentation to update
- changelog.d/0854-selection-history.md with README and usability entries. Record independent reproduction steps here.

## Outcome
Source candidate prepared at the assigned base. Both static HCI audits reported zero findings. Changelog check found 15 applicable fragments. Independent arithmetic checks used 91,528 synthetic width and font combinations at 1x and 1.5x. The computed cells were disjoint and in bounds. Every row at or above the preferred width reached the target and preserved room for four digits with padding. The 18,208 constrained combinations below target include rows as narrow as 48 pixels for all three axes. This is a layout calculation only. The Hub owns the actual screen sweep, native tests and independent review.

## Sources and boundaries
- Task 0846, C:/blab/baseline846/report.log lines 44-50 and tests/test_hci.cpp (target_limit and check_controls) identify three vector drag labels with 14,214 observations. src/editor/ui.cpp (vec3_min_width and vec3_field) partitions each axis into adjacent, disjoint scrub and numeric regions. The earlier four-digit constraint in src/editor/panels.cpp (vec3_rect) still moves the fields below the property title as needed. A very narrow row reduces the letter area before taking the space for digits. Existing float_field scrub, keyboard editing and expression commit paths remain in use.
- src/editor/panels.cpp (draw_hierarchy) marks the active selected row with a stripe and its object number, and exposes the hovered object's number and name. src/editor/scene_overlays.cpp adds the same active ID and a multi-selection count in unused toolbar space when viewport labels are on. The existing breadcrumb, projection, record and edit controls retain their priority. src/editor/scene_view.cpp (draw_game_view and set_active_camera) places object numbers before camera names in the actual chooser. These numbers identify objects within the scene, without changing names or files.
- src/editor/keymap.cpp (undo_target and window_action), editing_window.cpp (edit_window_has_mouse) and history_window.cpp (draw_history_window) use the same pointer rules for Board, Paper, Editing and Scene. The target identifies routing, not whether the stack has a step or a modal is allowing shortcuts. Image controls previously vanished on the empty scene return path. They now remain above a scrollable scene list. The status button in command_palette.cpp (draw_statusbar_hint) is explicitly scene-only.

## Independent checks
1. Run the 0854: filter in editor and hci. See tests/test_editor.cpp (tests_selection_0854) and tests/test_hci.cpp (the X Y Z boundary case). Include the existing narrow Inspector, camera dropdown, task 0254 History, editing document, keyboard and 0851 Inspector cases.
2. On both themes at 1x and 1.5x, place two identically named cubes in line with the camera. Pick the front one, check the ID in Hierarchy and Scene, select its namesake from the tree and move with the arrows. Zoom in Scene without changing selection. Try the same with labels off. Select two items and check the active marker and count in a wide Scene view. In Game choose between cameras sharing a name. Fill the Hierarchy with 120 extra rows. Confirm the full active object number appears left of the scrollbar, including its last digit (src/editor/ui.cpp, begin_scroll). Check the camera owner ID and that the selected cube stays selected.
3. With scratch files and no scene steps, open a small image in Editing and apply an Exposure step. Verify both image buttons in History before and after adding a scene change. Move between Editing and History, compare the destination header with actual Undo, and verify each stack independently. Check a long scene list with the wheel, then inspect Board and Paper routing.
4. Drag X, Y and Z from the last pixel of each letter region. Verify only that axis changes. Click the first pixel of each adjacent number, type a value or cancel with Escape. Check the position, rotation and scale fields in a narrow Inspector and compare all 12 configurations against 0846. Do not claim all targets reached on the basis of the arithmetic audit.

## Linux follow-up from the 0863 matrix
At a3ec6f29, Ubuntu recorded six failures at tests/test_hci.cpp:4797 and 2,142 small-handle observations at 1024 by 640, 1.5x, across Light and Dark. The three 15 by 29 pixel drag labels shared one row with four-digit inputs. When the full row cannot fit those inputs and their target widths, use the space alongside the property title for X and the existing second row for Y and Z, provided two cells fit. Preserve the existing single line for the three axes wherever it fits, the same two-row height, separate label menu, component IDs and editing behavior. Keep the constrained fallback for narrower custom panes.

Hub checks on Linux and Windows include the unchanged 0863 target and four-digit assertions, 0854 edge drags, the 0493 narrow Inspector and 0851 editing cases, and the full sweep. Require no small-handle observations on the twelve default configurations. Check that the property label stays outside the X control and the two lower cells remain disjoint.
