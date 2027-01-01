# 1707 decal-opening
- **Status:** in review
- **Authorization:** Owner requested fixes to release failures.
- **Requirements:** Existing feature behavior
- **Decisions:** No architectural changes
- **PR:** #557
## Goal
Repair 1645 doorway and window coverage including resize, save, delete and undo. Preserve real opening geometry. Inspect for changed fixture assumptions or actual product issues.
## Scope
|Owner|Files|
|---|---|
|Implementer|src/scene/decal_projection.cpp, src/editor/decal_editor.cpp and tests/test_decal_architecture.cpp, this spec and changelog.d/1707-decal-opening.md|
|Hub|Native builds and combined verification|
## Acceptance
Fix the corresponding CI failures from job 164361935031 (C:/bdwork/164361935031.log). Do not weaken tests. Pin product fixes with regression coverage. Explain any stale test changes with evidence. Confirm affected groups locally and on hosted builds.

## Evidence
On candidate 40e268b1c, Linux job 164361935031 logged a door at z = 0 and a window at z = 2.2. The editor's clear_opening_position in src/editor/blockout_editor.cpp places the second opening clear of the first. The fixture added 1.25 m to that automatic offset. With the sign ending at z = 1.9 and the window starting at z = 1.8, only 0.10 square metres of the window fit. The measured 1.90 square metres behind the wall and 7.22 in front account for all 9.12 square metres. The resized opening exposed 2.62, exactly 0.72 more.

The fixture now sets the specified centre directly and checks both opening positions. The original coverage assertions still require 2.60 square metres behind the wall, 3.32 after resizing, 9.12 after deletion and 3.32 after undo. The new front area check after resizing requires 5.80. The combined Room and decal checks passed on Windows Full (688) and Linux (709), including optimized Linux UV arithmetic.

Independent review approved the combined changes. See C:/bdwork/win1707.log and C:/bdwork/audit1650/test1707.log. Hosted CI remains pending.
