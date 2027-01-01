# 1695 Keep History reachable in short panels
- **Status:** in review
- **Authorization:** Owner requested editor-wide mouse audit and local fixes.
- **Requirements:** Q-05
- **Decisions:** ADR 0085 F6
- **Implementation:** Implementer
- **PR:** Withheld by owner request

## Goal
Reach image Undo and Redo and all scene steps with the mouse even when the fixed rows fill the History dock.

## Scope
Keep regular-size behavior and independent stacks. Preserve keyboard shortcut routing.

## Likely files
|Role|Files|
|---|---|
|Implementer|src/editor/history_window.cpp, tests/test_hci.cpp, this spec and changelog.d/1695-history.md|
|Hub|Shared builds and desktop replay|

Disjoint from 1694 Editing.

## Acceptance criteria
1. Scroll and click image Undo and Redo and scene rows including Start and Redo at 100% and scaled UI.
2. Image changes stay independent of scene changes. Clip the content to the panel.
3. Keep regular-size behavior as covered by tests/test_editor.cpp round 0854.

## Tests and checks to run
The hub runs filter 1695, hci and editor groups and shared verification. No geometry stress section applies.

## Risks and edge cases
Check the empty scene stack and the adjacent tab after the short panel scrolls.

## Documentation to update
The round fragment includes README and usability lines.

## Outcome
The shared candidate in C:/bd127 scrolls the entire panel in Editor::draw_history_window when a full scene row cannot fit. The 1695 test in tests/test_hci.cpp exercises wheel and mouse input at 100% and 150%. Eight filters passed on Windows Full and Lite (279 checks each) and WSL Linux in local-build/verification/audit1650/*95.log. Independent review95 approved. Desktop replay and broader groups remain separate.
