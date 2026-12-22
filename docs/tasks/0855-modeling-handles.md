# 0855: Modeling guidance and Blockout dimensions

- **Status:** in review
- **Authorization:** Owner-approved Modeling, Tools, modifiers and Blockout plan via Hub
- **Requirements:** R-02, R-03, R-08
- **Decisions:** ADR 0191, ADR 0192. Reuse existing handle geometry and command owners.
- **Implementation:** Assigned editor worker with joined checks through Hub
- **PR:** [#548](https://github.com/EmilianoManaloIV/blendity/pull/548)

## Goal
Read the dimension a Blockout handle controls before moving it and choose between coincident handles. Understand the prerequisites for modeling operations.

## Scope
- In scope are hover labels, a chooser for ambiguous projected hits, N-gon guidance and modifier prerequisites.
- Exclude topology algorithms, modifier evaluation, model serialization and material assignment changes.

## Likely files
- src/editor/blockout_handles.cpp, editor.h, editor.cpp, command_palette.cpp, tools_window.cpp and panels.cpp
- tests/test_blockout.cpp and changelog.d/0855-modeling-handles.md

## Acceptance criteria
1. Hover identifies the dimension and current value on L and U stairs, openings and scaled shell pieces before any movement or edit.
2. A single hit starts its drag on the first press. Ambiguous hits allow a choice. Choosing or dismissing makes no edit. Recheck the current target before a chosen drag.
3. Modelers can understand N-gon grouping and modifier prerequisites. Retain actionable refusals for unsupported operations.
4. Snapping, Escape, Undo and reopen use ordinary owner paths. Geometry and material ownership are unaffected by preview and selection.

## Tests and checks to run
- Hub runs the 0855 filter and Blockout, modifier, editor and HCI groups on Windows and Linux, plus pushpull, modifiers_ngon and editor stress and full CI per ADR 0134.
- Static checks in this checkout. No builds or launches here.

## Risks and edge cases
Camera-aligned handles, adjacent targets, scaled parent transforms, stale popup state after a scene or selection change, pinned inspectors and narrow windows.

## Documentation to update
- Task fragment including README and usability rows and this spec.

## Outcome
Implemented in the editor. Runtime checks remain with the Hub.

## Using the handles
Hover a square in the Scene to read the dimension and value. Drag directly to use the nearest dimension. If the label offers a choice, click without moving, choose a dimension and then drag the same handle. An outline insert asks before adding a point only when another handle shares its center pixel. Escape closes the chooser or cancels a drag. Hold Ctrl during the drag to bypass snapping.

Apply Modifiers now explains selection, shape keys and stack requirements in Modeling Tools, Mesh, search and the Inspector. Apply All on a live Blockout stack still directs you to Bake to Mesh. N-gon mode groups flat neighbours with the same material for editing. It leaves the stored faces intact.

## Evidence
- `src/editor/blockout_handles.cpp` uses the same handle_text for hover and drag and the same projection for picking and choosing. `src/scene/blockout_object.cpp` defines room growth at lines 727 to 750 and the underlying handle locations in blockout_handles. Shell numbers are authored thicknesses in Blockout space.
- `src/editor/tools_window.cpp` defines apply_modifiers_availability against the existing mesh_op owner in `src/editor/editor.cpp` near line 4969. `src/editor/panels.cpp` rechecks modifier copy targets. See `tests/test_blockout_modifiers.cpp` near line 535 for the live stack refusal and `tests/test_modeling.cpp` near line 14275 for the material boundary control.
- `tests/test_blockout.cpp` adds six Modeling (0855) cases including Light theme, both stair turns, shell and opening labels, a coincident wall and face, snapping, Escape, Undo, reopening, N-gon boundaries and modifier prerequisites. No runtime result claimed here.

- Linux joined verification exposed repeated-press framing and dense outline click regressions. src/editor/scene_view.cpp consumes double_clicked separately from pressed. The handle owner now consumes both, following src/editor/puppet_ui.cpp. The chooser test also checks unchanged projection. Retest the 240-corner outline and Modeling (0855) filters through the Hub.
