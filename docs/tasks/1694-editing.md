# 1694: Keep render edits and readable controls

- **Status:** in review
- **Authorization:** Owner application-wide mouse audit and repair instructions, local only.
- **Requirements:** R-01, R-05, R-07, Q-03, Q-05
- **Decisions:** ADR 0058
- **Implementation:** Implementer
- **PR:** Local only

## Goal
Open Editing from the guide, retain the work on the current render and keep the adjustment controls readable.

## Reproduction
Windows installed Full 2B996AB34C5C. Mouse1692 Arcade. Editing layout, Render tab, Render (CPU raster 1280x720), Develop the Last Render. Status reports success but Render stays selected. Select Editing. Drag its right divider to 467 pixels. Preset, Before / After, Undo and Redo truncate. Cinematic Teal-Orange adds four adjustments. Undo and Redo. Develop the Last Render again. All four adjustments disappear with no undo.
## Scope
Use the existing document, render pixels, panel controls and dock. Keep explicit file and texture opens, render algorithms and formats intact.

## Likely files
|Role|Files|
|---|---|
|Implementer|src/editor/editing_window.cpp, tests/test_editor.cpp, this spec, changelog.d/1694-editing.md|
|Hub|All Windows and WSL builds and desktop verification|

These fixes share an editor function group. Implement sequentially.

## Acceptance criteria
Focus the Editing tab on successful Develop the Last Render. Reopening the identical in-memory render must preserve edits, masks, history and comparison position. Distinguish file/texture and actual new render pixels even of equal size. Preserve meaningful view settings and handle in-flight opens correctly. Do not alter explicit open of different sources. A missing render leaves the document intact. Reflow the preset, comparison, Undo and Redo controls in narrow panels including 459, 460 and 467 px at normal and scaled UI. Keep the full width usable. Test through real mouse events on the guide and controls, including save-independent document history, and pixel data. No render algorithm or data format changes.

## Tests and checks to run
The hub runs filter 1694, the editor group and the desktop replay. No geometry stress section applies.

## Risks and edge cases
Saving a render assigns a source path. A pending read can finish after the guide click. Linear light uses the current view and exposure while the 8-bit picture already includes them.

## Documentation to update
The round fragment includes README and usability lines.

## Outcome
The shared candidate in C:/bd127 uses Editor::edit_open_render to compare the live source with the incoming RGBA values and cancel a superseded file read. Editor::draw_edit_panel uses measured cells for the four controls. tests_editing_1694 in tests/test_editor.cpp covers the guide, history, source changes, view settings and widths at 100% and 150%. Eight filters passed on Windows Full and Lite (279 checks each) and WSL Linux in local-build/verification/audit1650/*95.log. Independent review95 approved. Desktop replay and broader groups remain separate.

Installed Windows Full Mouse1692 replay at 467px: rendered 1280x720, opened in Editing, applied Cinematic Teal-Orange, used Undo and Redo, enabled Before / After and dragged its divider from x142 to x198. Reopening through Render kept all four adjustments, the comparison position and Undo. Guide focus covered separately by automated mouse input.
