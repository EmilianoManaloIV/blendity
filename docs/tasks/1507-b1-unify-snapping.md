# 1507: Unify snapping

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task B1 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Unify snapping as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for B1 is the behavior below. Dependencies include C7.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/editor/blockout_tool.cpp, blockout_handles.cpp, the snap controls in blockout_editor.cpp, blockout_snap.h and tests/test_blockout_snap.cpp. The Hub owns registration, Learn and shared transform wiring.

## Acceptance criteria
1. Show Free, Blockout and Editor on creation, selection, movement and resizing. Check multi-select, shortcuts and last-used mode.
2. Use the existing project placement key and console command. Invalid input must preserve the last choice. Switching mode must preserve selected roots and pieces and leave geometry alone.
3. Free and Ctrl bypass handle snapping. Blockout uses architectural targets and grid. Editor follows editor grid settings. Exclude moving pieces from snap targets. Keep typed distances exact.

## Tests and checks to run
Exercise viewport selection, mixed selection, return to Draw Piece, invalid values, grid policies and temporary overrides. Run blockout, editor and artist126 placement checks in scratch under Hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1507-b1-unify-snapping.md

## Outcome
Local candidate on 5e67f8624. The Scene and Inspector share the project placement setting via blockout_snap::mode. Editor::blockout_snap_t, blockout_planar_move and blockout_move_snap use the selected mode. The regression cases in tests/test_blockout_snap.cpp cover G/X movement, group movement, Ctrl resize, grid settings, selection, invalid input and reopening.

Passed git diff --check, py tools/dev/changelog.py check (471 fragments) and py -B -m unittest discover -s tests/artist126/uiwire -p test_editor_layout.py (6 source checks). Review finding 2 authorizes repairs to blockout_join.cpp, modal_transform.cpp, scene_view.cpp, the Applied cache in editor.h, and the movement lesson. Exercise whole roots and pieces with the magnet both off and on, including typed distances. Native verification and independent re-review remain with the Hub. Preserve the existing Ctrl grid movement tested by tests/test_blockout_join.cpp while keeping the temporary Ctrl bypass for drawing and resizing.