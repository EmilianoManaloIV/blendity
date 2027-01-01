# 1689 Board opens an existing paper without creating a blank copy
- **Status:** in review
- **Authorization:** Owner requested mouse-first application audit and local repairs.
## Acceptance
Installed Full, isolated Mouse1688 Arcade project. Drawing > Board > Boards > New Paper Here made Paper.paper. Double-click opened Draw and left an unused blank 64-byte Paper 2.paper. Board.board references only the original. Open the selected existing paper before changing the drawing source. Invalid or missing paper must not create a new file or switch source. Respect version control locks. Verify the first open and reopening leave a single paper, a stroke survives, and intentional new paper creation still works. No cleanup of existing user files.
## Ownership
|Role|Files|
|---|---|
|Implementer|src/editor/board_window.cpp, tests/test_board.cpp, this spec, changelog.d/1689-board.md|
|Independent acceptance and review|read only|
|Hub|builds, native replay, local install|
Disjoint from Sequencer 1688. Hub owns all verification builds.

## Implementation and evidence
The isolated Board.board at C:/bdwork/Mouse1688/Arcade/Assets/Boards references only Paper.paper. The first double-click also created Paper 2.paper. In src/editor/board_window.cpp, board_open_paper_item now opens the requested file before switching the Draw source. The previous order called paper_ensure_open in src/editor/sketch_pad.cpp and could create a blank sheet. Existing external references are checked before paper_take_in can copy them. The version control guard and paper_open failure leave the current source in place.

The mouse test in tests/test_board.cpp counts files after New Paper Here, the first double-click, reopening and intentional creation. It checks the stroke and undo history. A separate test exercises invalid and missing files from the Game source. The hub owns builds, test results and the desktop replay.

## Desktop audit before repair
Windows Full BA42E30B. In the Drawing workspace a blue Felt Pen mark disappeared and reappeared with the selected Layer 2 eye. The scene drawing remained separate from the Board paper. Board > Boards > New Paper Here, then double-click the paper. Drew the two arms of a check mark on separate layers, added a mask to Layer 2 and hid it. Only the first arm remained. Showing it again and saving gave a complete check mark on the Board. Board.board references only Paper.paper, with two sketch strokes and a mask. The unused 64-byte Paper 2.paper appeared on first open. See C:/bdwork/Mouse1688/Arcade/Assets/Papers and Boards.

## Combined verification
Windows 1.2.7 Full passed 533 focused checks and Lite passed 530. The 36 Sequencer mouse checks include a sixth trigger and partially scrolled track drag. Board coverage includes 24 paper checks and 5 window checks. Seven WSL filters passed, including the clip drag and trigger key tests. Evidence in local-build/verification/audit1650/*-board89.log and linux*-1689.log. Both independent reviews approved. Physical desktop replay on the candidate confirmed the saved scene drawing returned. A first candidate window disappeared before restore, cause unknown. A fresh launch exited normally. The desktop was in use so post-fix manual verification of repeated Add Trigger clicks and Board file counts remains pending. No native engine changes.

## Installed replay
Installed Full 4D85969C, Mouse1689 Arcade. New Paper Here and double click, draw a check on two layers, mask, save and reopen. Exactly one Paper.paper, 490 bytes.
