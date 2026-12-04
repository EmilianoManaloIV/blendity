# 0674: Keep keyboard focus when Alt is released with another key held

- **Status:** in review
- **Authorization:** The owner approved the performance and correctness batch in the Blendity Hub on 2026-12-03.
- **Requirements:** R-07, Q-04
- **Decisions:** Preserve the Alt-alone menu access rule in ADR 0145.
- **Implementation:** Editor input implementer with independent testing and review. This round is independent of the rendering, importer and asset-library scopes.
- **PR:** Pending. Targets main.

## Goal

Releasing Alt keeps the current editor focus when a different key was already held. Pressing and releasing Alt by itself can still focus the menu.

## Scope

- In: Apply the existing Alt-alone interaction rule to another key held before Alt down and across Alt release. Test real headless input frames and positive Alt-alone access.
- Out: New shortcuts, global keyboard hooks, changing Alt drag or menu navigation behavior, and preset-specific remaps.

## Likely files

- `src/editor/keymap.cpp` in `alt_alone_poll`, `tests/test_hci.cpp` and `changelog.d/0674-alt-held-key-focus.md`.

## Acceptance criteria

1. In a normal editor panel, hold an ordinary unbound key, press Alt, then release Alt with the other key still held. Verify genuine held-key state and preserve the existing focus. Verify a plain Alt press and release focuses File.
2. Preserve the existing behavior for another key going down/up during Alt, Alt-orbit, Ctrl/Shift combinations, and release of the prior key followed by a later Alt-alone gesture.
3. Verify keyboard navigation through the normal editor input route, without OS-level automation or hardware repeat dependence.

## Tests and checks to run

- Use the existing keyboard focus HCI fixture and the targeted red reproduction. Run Windows and Linux affected local groups and the full hosted suite.

## Risks and edge cases

- New key-press events and persistent held-key state are different. Account for the existing Alt state and both holding orders.
- Retain the focus/menu behavior when Alt really was the only input, including focus dismissal and mouse drag controls already covered by ADR 0145.

## Documentation to update

- Add a round changelog fragment with the corrected keyboard sequence and test evidence.

## Outcome

A scratch driver linked exclusively against the published `de24c897` product objects. It replayed separate headless frames with F7 down, Alt down and Alt up. F7 stayed down, Alt was up and File became focused. The plain Alt control also focused File, as expected. In `alt_alone_poll`, the current other-key check detects a newly pressed ordinary key. It misses an ordinary key already held across frames. The baseline driver deliberately exits 1 when it detects this error. [Keyboard focus decision](../decisions/0145-keyboard-focus.md) · [Alt-alone input handler](../../src/editor/keymap.cpp) · [Existing HCI fixture](../../tests/test_hci.cpp)

The candidate treats a held ordinary key as part of the gesture. The focused headless test keeps F7 held across both Alt events, then releases F7 before sending a fresh Alt press and release. The HCI tap helper now emits paired events. The Alt+Tab case releases Tab before the independent Alt-orbit case starts. The dependency-free MSVC 14.51 build passed all seven focused assertions, 2,217 HCI checks and 4,468 editor checks. WSL Linux reproduced the one expected failure with the stock input handler, then passed all seven focused assertions, 2,215 HCI checks and 4,447 editor checks with the candidate.

The Windows build with optional libraries also passed 2,220 HCI and 4,481 editor checks with task 0671's material candidate in the same build. Independent review checked the key transition and the Alt-orbit fixture. The hosted checks remain part of the publication gate.
