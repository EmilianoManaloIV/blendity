# 1690: Retire the 2D Drawing windows

- **Status:** in review
- **Authorization:** Owner requested removal of Drawing and ongoing application audit. Local only.
- **Requirements:** R-01, R-03, R-15 as revised by ADR 0255 for 2D authoring.
- **Decisions:** ADR 0255 preserves saved window IDs and existing artwork.
- **Implementation:** Implementer in the shared candidate C:/bd127.
- **PR:** Local work only.

## Goal
Artists can reopen their saved arrangements and use Board, Scene and modeling tools after the 2D editor retires.

## Scope
Remove Draw and Layers from docks, menus, workspaces, the palette and custom tools. Preserve surviving tabs,
including in floating windows. Round 1691 handles Board and Learn. Round 1692 handles drawing input.

## Likely files
| Role | Files |
|---|---|
| Implementer | src/editor/editor.cpp, editor_windows.cpp, workspaces.cpp, custom_panels.cpp, command_palette.cpp, tab_strip.cpp, modules.cpp, retired_windows.h, tests/test_editor.cpp, tests/test_hci.cpp, this spec, changelog.d/1690-docks.md |
| Hub | Integration, builds and installed mouse replay |

## Acceptance criteria
1. Retire Draw and Layers, Drawing and Drawing with References. Keep Board accessible and preserve IDs.
2. Restore mixed docks with their surviving order and current tab. Collapse empty splits, use Default for an
   empty main layout and skip empty floating windows.
3. Omit retired actions from custom tools, menus and palette. Preserve 3D modeling and saved artwork.

## Tests and checks to run
Run the 1690 filter, editor and hci in the hub's Windows Full/Lite and Linux builds, then installed mouse
replay. Geometry stress does not apply to dock and command visibility changes.

## Risks and edge cases
Test nested splits, selected tabs after removed entries, floating windows with only retired entries and
old custom tools alongside preserved shortcuts. Use a scratch project and trash. No deletion of user files.

## Documentation to update
See changelog.d/1690-docks.md. Round 1693 handles retired guide links.

## Outcome
Source inspection in C:/bd127 covered Editor::dock_parse, dock_reset and restore_windows, the Window and
Add Tab menus, palette_entries, panel_add and preferences. The 1690 tests exercise old serialized docks,
menus, palette and custom entries. Build, runtime checks and independent review await hub integration.

The initial edit removed the adjacent Network and Version Control dispatch cases. Restored both from
Blendity-1.2.7 src/editor/editor.cpp lines 2297–2298. The 1690 regression checks Project Git and Refresh
Nearby Sessions, or the rendered unavailable message in Lite. Save Layout now reserves both retired
names case-insensitively to prevent a saved custom workspace from losing its identity on reload.

The obsolete duplicate Scene pen stroke, sketch hint, Draw menu and console-reach cases in test_editor.cpp
now cover command rejection, Board access and surviving tool modes. The HCI sweep skips retired windows.
Round 509's Draw and Layers toolbar checks retired with those controls. Round 510 tests Board Paste on two
sizes. Round 570 retains the Bevel and Recess shortcut checks. Its three sketch construction operations
retired with the sketch commands. Layout sweeps now use Reference & Planning.

## Windows verification and review
The candidate in C:/bd127 passed independent review after restoring Network and Version Control dispatch, preserving empty Object wheels, restoring the Move gizmo, retaining camera-only layers and protecting Board exports. Each Windows edition passed eight focused filters (2,150 checks). Separately Board passed 809, input 1,275 and sketch 166. These overlap the focused filters. See local-build/verification/audit1650/*-board92.log, *-group92.log and *-extra92.log. The default Dark 1366x768 sweep reported no Tab-order breaks in 187 screens. It counted 1,410 hand-drawn controls without a keyboard stop and many small targets. This is not full keyboard accessibility certification.

Windows Full mouse replay in C:/bdwork/Mouse1692/Arcade, cloned from Mouse1688. Opening the former Drawing workspace showed Board and Scene, with Inspector and Hierarchy at right. The blue check mark remained visible. Double-click selected the reference. The Boards menu offered Add Paper and no creation. The layout list omitted both Drawing layouts. The Plane showed all three Move arrows. Git branches opened Version Control with Project Git, GitHub and Repository Setup. File Save preserved all six sketch lines and both paper hashes. One desktop click timed out while the GPU opened and worked on retry. Only test code changed after this replay. No live project, engine package, GitHub branch or PR changed.

Linux passed the same eight filters, complete Board (809), input (1275), sketch (166) and layouts: each stage checks. See local-build/verification/audit1650/linux*-1692.log and linux*-group92.log. Full editor and HCI groups, CI and native engine runs were not performed for this local change.
