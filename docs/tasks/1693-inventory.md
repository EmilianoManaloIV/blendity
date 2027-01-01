# 1693 Synchronize the command inventory and drawing guide
- **Status:** in review
- **Authorization:** Owner requested removal of Drawing and ongoing decal fixes.
## Acceptance
ADR 0255. Remove stale 2D commands from the sweep, cover decal cancel, retire inaccessible sketch measurements and explain legacy files. Keep paint measurements. Verify registration using tools/sweep_commands.py --check.
## Ownership
|Role|Files|
|---|---|
|Hub integration|tools/sweep_commands.py, stress/sweep_commands.inc, stress/stress_survey.inc, docs/guides/drawing.md, this spec and changelog.d/1693-inventory.md|
Disjoint from 1690-92. Consumes 1692 command list.

Hub also reconciles the pending README insertion in changelog.d/1689-board.md. Its double-click advice became obsolete before folding.

## Windows verification and review
The candidate in C:/bd127 passed independent review after restoring Network and Version Control dispatch, preserving empty Object wheels, restoring the Move gizmo, retaining camera-only layers and protecting Board exports. Each Windows edition passed eight focused filters (2,150 checks). Separately Board passed 809, input 1,275 and sketch 166. These overlap the focused filters. See local-build/verification/audit1650/*-board92.log, *-group92.log and *-extra92.log. The default Dark 1366x768 sweep reported no Tab-order breaks in 187 screens. It counted 1,410 hand-drawn controls without a keyboard stop and many small targets. This is not full keyboard accessibility certification.

Windows Full mouse replay in C:/bdwork/Mouse1692/Arcade, cloned from Mouse1688. Opening the former Drawing workspace showed Board and Scene, with Inspector and Hierarchy at right. The blue check mark remained visible. Double-click selected the reference. The Boards menu offered Add Paper and no creation. The layout list omitted both Drawing layouts. The Plane showed all three Move arrows. Git branches opened Version Control with Project Git, GitHub and Repository Setup. File Save preserved all six sketch lines and both paper hashes. One desktop click timed out while the GPU opened and worked on retry. Only test code changed after this replay. No live project, engine package, GitHub branch or PR changed.

Linux passed the same eight filters, complete Board (809), input (1275), sketch (166) and layouts: each stage checks. See local-build/verification/audit1650/linux*-1692.log and linux*-group92.log. Full editor and HCI groups, CI and native engine runs were not performed for this local change.
