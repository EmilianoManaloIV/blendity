# 1691: Retire 2D Drawing on the Board and in Learn

- **Status:** in review
- **Authorization:** Owner requested removal of Drawing and ongoing application audit. Local only.
- **Requirements:** R-07, R-15 as revised by ADR 0255 for 2D authoring
- **Decisions:** ADR 0255 supersedes ADR 0187 for editing
- **Implementation:** project implementer
- **PR:** Local candidate

## Goal
Artists can still use saved papers as references and storyboard cards. Learn points to supported tools.

## Scope
Remove paper creation and editing from Board interactions. Keep existing files, board references and export.
Replace retired instructions and Try-its while preserving lesson IDs and indices. Round 1690 handles docks
and round 1692 handles sketch and paper input.

## Likely files
| Role | Files |
|---|---|
| Implementer | src/editor/board_window.cpp, src/editor/lessons.cpp, tests/test_board.cpp, this spec, changelog.d/1691-board.md |
| Implementer, additional hub assignment | tests/test_assets.cpp, round 391 paper card fixture |
| Hub | Integration, builds and installed mouse replay |

## Acceptance criteria
1. Boards has no New Paper Here. Double-click selects the reference without opening an editor. The retired
   board commands neither open nor create papers.
2. Existing papers display by name or Project drop, persist on boards, export and render as Sequencer cards.
   Reading and arranging references leaves paper bytes intact.
3. Refuse .paper export destinations in any case. Invalidate thumbnails after external changes on the same
   board. An unreadable paper must not produce an export of its last cached image.
4. Learn offers supported actions, retains the existing topic order and keeps 3D construction, VR and paint.

## Tests and checks to run
Run the 1691 filter and the round 391 paper card test, then board, assets and editor in the hub's Windows
Full/Lite and Linux builds. Replay the installed mouse path. No geometry change requires geometry stress.

## Risks and edge cases
Missing and malformed papers must remain unreadable without triggering new files. Keep the original path for
a Project drop outside Assets/Papers. Preserve cached pictures for the Sequencer.

## Documentation to update
See changelog.d/1691-board.md for the Board, Learn and shared documentation changes.

## Outcome
Source inspection confirmed the retired Board paths and lesson actions were removed. The round 325 tests for
paper creation, live editing and rename were replaced by tests of serialized references, menu and mouse input,
missing and damaged files, board persistence and export. The retired Drawing layout checks now exercise a
Board beside Scene. The round 391 card test uses a scratch fixture and checks the composited colour.
Build, runtime checks and independent review await hub integration.

Independent acceptance found a header-only paper could appear as a blank page. Require the serialized page dimensions before displaying or exporting that reference. Keep the file untouched.

Review follow-up covers deletion, malformed page fields, restoration, failed exports and protected .paper
destinations in tests/test_board.cpp. Board checks file size and full modification time. Export aborts on an
unreadable included page. The hub owns numeric validation in scene_io.cpp and the verification rerun.

## Windows verification and review
The candidate in C:/bd127 passed independent review after restoring Network and Version Control dispatch, preserving empty Object wheels, restoring the Move gizmo, retaining camera-only layers and protecting Board exports. Each Windows edition passed eight focused filters (2,150 checks). Separately Board passed 809, input 1,275 and sketch 166. These overlap the focused filters. See local-build/verification/audit1650/*-board92.log, *-group92.log and *-extra92.log. The default Dark 1366x768 sweep reported no Tab-order breaks in 187 screens. It counted 1,410 hand-drawn controls without a keyboard stop and many small targets. This is not full keyboard accessibility certification.

Windows Full mouse replay in C:/bdwork/Mouse1692/Arcade, cloned from Mouse1688. Opening the former Drawing workspace showed Board and Scene, with Inspector and Hierarchy at right. The blue check mark remained visible. Double-click selected the reference. The Boards menu offered Add Paper and no creation. The layout list omitted both Drawing layouts. The Plane showed all three Move arrows. Git branches opened Version Control with Project Git, GitHub and Repository Setup. File Save preserved all six sketch lines and both paper hashes. One desktop click timed out while the GPU opened and worked on retry. Only test code changed after this replay. No live project, engine package, GitHub branch or PR changed.

Linux passed the same eight filters, complete Board (809), input (1275), sketch (166) and layouts: each stage checks. See local-build/verification/audit1650/linux*-1692.log and linux*-group92.log. Full editor and HCI groups, CI and native engine runs were not performed for this local change.
