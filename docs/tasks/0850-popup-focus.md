# 0850: Keep keyboard focus and explanations across popup interactions

- **Status:** in review
- **Authorization:** Owner-approved Studio 0850 assignment through Hub
- **Requirements:** R-01, R-07, R-08, U-03
- **Decisions:** ADR 0145, ADR 0191, ADR 0192
- **Implementation:** assigned toolkit worker
- **PR:** Hub integration pending

## Goal
Keyboard users can return to a popup opener, read why a choice is unavailable and continue without firing an unintended action.

## Scope
- In scope are shared popup, menu and button interaction, disabled reasons, and focused dialog controls.
- Preferences, numeric editing and individual action predicates are separate assignments. Preserve combo handling and the menu bar's existing enabled-row traversal.

## Likely files
- `src/editor/ui.h` and `src/editor/ui.cpp` for popup and control state
- `src/editor/command_palette.cpp` and `src/editor/uv_editor.cpp` for existing Quick Favorites and UV More menu explanations
- `tests/test_hci.cpp` for keyboard and pointer fixtures

## Acceptance criteria
1. Tab and reverse Tab respect the popup. Keyboard close restores the opener when still present. Arrows navigate enabled menu choices and Escape returns one level.
2. Enter activates once. Typing owns its keys. An unavailable choice explains its state without dispatch, even with reduced hints.
3. Mouse and supported touch taps do not double fire. A press interrupted by disabled state cannot be completed later. A stale disabled explanation cannot suppress help at the same bounds in another frame.
4. Existing focus, menu traversal, dialog, typing and combo tests remain valid.

## Tests and checks to run
Hub runs the `0850:` filter followed by HCI, input and editor groups, Windows and Linux, editor stress and CI per ADR 0134. Check the HCI audits and fragment separately.

## Risks and edge cases
An opener can disappear before the next frame. A combo owns its list keys. Closing a parent must discard child focus. Mouse input should relinquish keyboard focus.

## Documentation to update
Record behavior, test status and limits in the task and `changelog.d/0850-popup-focus.md`.

## Outcome
The five `0850:` cases in `tests/test_hci.cpp` cover a differently named opener, a vanished opener, menu-to-dialog transfer, Tab in both directions, arrows, Enter, Space, Escape, pointer cancellation and disabled-state changes. The editor cases use `action:edit.palette` with `action:edit.duplicate` while typing and `action:edit.favorites` with `palette:uv unwrap`. `Context::begin_frame` clears a prior reason. `Context::button_enabled` already cancels an interrupted press under 0847. `Context::menu_item` accepts an explicit explanation, preserves a refused press through release and keeps ordinary disabled rows outside keyboard traversal. `Context::focus_enter_popup` and `restore_opener` retain the invoking stop for a keyboard-owned popup. The pointer relinquishes that return destination.

Task 0849 supplies the brief-help check for multiline warnings in `tests/test_editor.cpp`. Its optional status hint is independent of popup reasons. This task does not change shortcut bindings or make the two-Escape sequence in the colour picker a one-key close. Touch here means a simulated toolkit tap or cancellation.

Static checks on 2026-12-20 found all ten changelog fragments applicable, zero label and consistency findings and the existing six Console references at baseline. The staged diff passed whitespace checks.

### Joined verification

Review found a press could survive an unavailable frame. The updated mouse and simulated touch cases in tests/test_hci.cpp cover refusal and the next successful click. Physical touch remains unverified.

Independent source review approved the corrected changes. See [0849](0849-personal-guidance.md#joined-verification) for the platform totals, test order and stress results.
