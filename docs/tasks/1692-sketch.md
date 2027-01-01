# 1692-sketch Retire 2D Drawing

- **Status:** in review
- **Authorization:** Owner requested removal of Drawing and ongoing application audit. Local only.
- **Requirements:** R-03, R-07 and the retirement of R-15 authoring under ADR 0255.
- **Decisions:** ADR 0255.
- **Implementation:** Implementer, shared candidate C:/bd127.
- **PR:** Local work only.

## Goal
Keep saved artwork available for reference and remove the 2D drawing controls from the editor.

## Scope
Retire the sketch and paper commands, pad controls, key bindings, quick menus, Scene and Game overlays and hints. Preserve file IO, thumbnails, modeling, VR and paint. Docks, Board, lessons and inventory are separate rounds.

## Likely files
|Role|Files|
|---|---|
|Implementer|src/editor/keymap.cpp editor_commands.cpp quick_menu.cpp hints.cpp sketch_pad.cpp scene_view.cpp scene_overlays.cpp and tests/test_sketch.cpp test_input.cpp, this spec, changelog.d/1692-sketch.md|
|Hub|integration and builds|

The hub added scene_overlays.cpp for the breadcrumb and approved the shared retired_drawing_command predicate. Round 1690 owns its declaration in retired_windows.h. No changes to editor.h.

## Acceptance criteria
1. Retired commands, bindings, menus and hints no longer offer 2D authoring. Pen input over Scene and Game leaves saved ink intact.
2. Legacy and unknown draw subverbs cannot start Polyline or reset a modeling stroke. Bare draw and the six 3D shape names still work.
3. Legacy scenes and papers retain their drawing data. Board and Sequencer read the saved pictures. Modeling, paint and VR still work.
4. Keep meaningful compatibility tests, replace obsolete authoring expectations with retirement coverage and document the replacements.

## Tests and checks to run
The hub owns the Windows Full and Lite and Linux builds, filtered 1692 checks, affected groups including sketch, input, editor, modeling, Board and VR, coverage checks and installed mouse replay. No geometry change or dedicated stress section in this round.

## Risks and edge cases
Check stale shortcuts and wheel slices beside surviving custom entries. Use a scratch project and trash for all runs. No deletion of user files.

## Documentation to update
changelog.d/1692-sketch.md covers input. Round 1693 owns the README replacement for the retired Draw guide.

## Outcome
Source review in C:/bd127 verified the command inventory, draw validation before tool state changes, the Scene and Game call sites and the Board thumbnail's use of sketch_zoom and sketch_screen_rect. Runtime checks and independent review are pending hub integration.

In tests/test_sketch.cpp the old pad, overlay, lesson, guide editing, brush, transform, selection, SVG editing, layer and paper authoring expectations from rounds 243–248, 253–254, 318–324, 388–390 and tasks 0841 and 0857 gave way to 1692 retirement checks. Retained correction and guide math, the lift solver, blend formulas, SVG parser edge cases, scene layer and brush compatibility, mask and fill IO, and all 1559 edge-path tests. Layer fixtures now build the saved data directly. The paper fixture checks the artboard and Bezier path.

In tests/test_input.cpp the round 548 fill and deselect case now checks real pen input over Scene and Game. The wheel preference round trip uses a modeling command with the same escaped label. The added preference fixture tests both retired and surviving entries.

Hub follow-up in src/scene/scene_io.cpp. A scene containing only an artboard is considered empty by the drawing tool. Preserve the artboard in the scene writer, including the case without ink. Verify legacy camera and canvas frames and artboard-only scenes in tests/test_sketch.cpp.
Hub also validates page aspect and color tokens in load_paper_text for 1691. ADR 0255 updates R-15 in docs/requirements.md.

## Windows verification and review
The candidate in C:/bd127 passed independent review after restoring Network and Version Control dispatch, preserving empty Object wheels, restoring the Move gizmo, retaining camera-only layers and protecting Board exports. Each Windows edition passed eight focused filters (2,150 checks). Separately Board passed 809, input 1,275 and sketch 166. These overlap the focused filters. See local-build/verification/audit1650/*-board92.log, *-group92.log and *-extra92.log. The default Dark 1366x768 sweep reported no Tab-order breaks in 187 screens. It counted 1,410 hand-drawn controls without a keyboard stop and many small targets. This is not full keyboard accessibility certification.

Windows Full mouse replay in C:/bdwork/Mouse1692/Arcade, cloned from Mouse1688. Opening the former Drawing workspace showed Board and Scene, with Inspector and Hierarchy at right. The blue check mark remained visible. Double-click selected the reference. The Boards menu offered Add Paper and no creation. The layout list omitted both Drawing layouts. The Plane showed all three Move arrows. Git branches opened Version Control with Project Git, GitHub and Repository Setup. File Save preserved all six sketch lines and both paper hashes. One desktop click timed out while the GPU opened and worked on retry. Only test code changed after this replay. No live project, engine package, GitHub branch or PR changed.

Linux passed the same eight filters, complete Board (809), input (1275), sketch (166) and layouts: each stage checks. See local-build/verification/audit1650/linux*-1692.log and linux*-group92.log. Full editor and HCI groups, CI and native engine runs were not performed for this local change.
