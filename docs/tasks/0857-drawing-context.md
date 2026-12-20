# 0857: Drawing context and input boundaries

- **Status:** in review
- **Authorization:** Hub assignment under the owner-approved Studio plan
- **Requirements:** R-14, R-15
- **Decisions:** ADR 0187, ADR 0191, ADR 0192
- **Implementation:** assigned editor worker with independent review and verification through Hub
- **PR:** [#548](https://github.com/EmilianoManaloIV/blendity/pull/548)

## Goal
Identify which drawing surface, layer and input mode will receive an edit, distinguish reference and image work from drawing, and prevent accidental strokes outside Draw.

## Scope
- In scope are Draw, Layers, Board and Editing context indicators and Draw input boundaries.
- Exclude changes to file formats, pressure hardware, painting algorithms and explicit Scene sketch tools.

## Likely files
- src/editor/sketch_pad.cpp, sketch_layers.cpp, board_window.cpp and editing_window.cpp
- tests/test_sketch.cpp

## Acceptance criteria
1. Identify active target, input mode and layer while drawing and changing tabs.
2. Exercise strokes, erasing and simulated pressure. Prevent Draw from painting through another window.
3. Confirm image Undo stays separate from strokes and changing tabs alone makes no edit.

## Tests and checks to run
- Hub runs the 0857 filter, sketch, editor, image, Board and HCI groups on Windows and Linux, editor stress and full CI per ADR 0134.
- Check fragments, labels, consistency and whitespace here. No builds or launches in this checkout.

## Risks and edge cases
Narrow docks, hidden controls, loss of capture, changing tabs mid-stroke, locked layers, detached windows and tools that deliberately support Scene drawing.

## Documentation to update
- Task fragment with README and usability rows. Distinguish simulated events from actual pen hardware.

## Outcome
Implemented on d2931eb9. Independent review and joined verification pending.

## Reading the drawing context
- Window > Draw shows the camera or Paper, current tool and numbered layer along the bottom when the tools are visible. The same number marks the active row in Layers. A locked, hidden or group layer cannot take ink. The eraser can affect other visible, unlocked layers.
- A stroke leaving Draw finishes at the last point inside. Move back and press again to resume drawing. If you switch tabs during an unfinished stroke, the preview is discarded. Eraser edits already applied still form one Undo step.
- Board arranges references and identifies its own history. Editing identifies the image and adjustment, comparison or mask mode. Undo with the pointer over the image changes its own history. The explicitly enabled Scene overlay remains separate.

## Evidence and verification
- `src/editor/sketch_pad.cpp` (draw_pad_hint, draw_pad_sketch, pad_finish_input and pad_retire_hidden) uses the view binding from `src/editor/sketch_view.cpp:20-30`. Main and detached windows retire hidden captures after dock_draw in `src/editor/editor.cpp` and `src/editor/editor_windows.cpp`. The existing owners for pressure and eraser changes are `src/editor/sketch_tool.cpp:157-175,466-508` and `src/editor/sketch_brushes.cpp` (sketch_erase_cut).
- `src/editor/sketch_layers.cpp:50-67` defines stroke eligibility. draw_layer_name identifies the active row. draw_board_toolbar in `src/editor/board_window.cpp` and draw_editing_canvas in `src/editor/editing_window.cpp` surface document state. Compare image shortcut handling in `src/editor/keymap.cpp` with `src/editor/editing_window.cpp` (edit_window_has_mouse).
- `tests/test_sketch.cpp` (tests_drawing_context_0857) adds synthetic pen samples at 0.25 and 0.75, eraser cuts and Undo, touch in Tablet Mode, a locked layer, camera and Paper changes, Board boundary checks for ink and shapes, hidden tab capture and image Undo. Review added vanishing point cancellation, selection ownership in the shared overlay and a bottom-left brush palette check. See `src/editor/sketch_select.cpp` (sketch_select_update) and `src/editor/paper.cpp` (paper_open, paper_new and paper_step). Retain the 0841 Scene control and 319 pad navigation tests.
- Simulated pressure and touch use editor events. They do not establish physical tablet, stylus driver, real pressure calibration or OS capture behaviour. Check those separately on a device. Verify both themes, detached tabs and narrow widths in the joined app.
