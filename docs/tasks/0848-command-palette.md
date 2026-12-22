# 0848: Reach every matching command and explain unavailable actions

- **Status:** in review
- **Authorization:** Owner-approved 0848 Studio assignment through the Hub, including ADR 0192.
- **Requirements:** R-01, R-07, U-03
- **Decisions:** ADR 0060 and ADR 0192
- **Implementation:** Assigned command palette worker using the 0846 stable route IDs
- **PR:** Hub integration pending

## Goal
Let artists reach the last matching command by keyboard or mouse, see how many matches exist and understand how to make Unwrap available.

## Scope
- In scope are palette navigation, result count, selection, availability feedback and guarded activation and the Unwrap owner query shared by the UV toolbar and overflow menu.
- The shared UI infrastructure, unrelated controls and shared documentation indexes belong to the Hub and sibling tasks. Search ranking and saved preferences remain unchanged.

## Likely files
- `src/editor/command_palette.cpp` (draw_palette_body, palette_run), `src/editor/uv_editor.cpp` (unwrap_availability, draw_uv_editor), `src/editor/editor.h`
- `tests/test_editor.cpp` (editor group)

## Acceptance criteria
1. With 0, 1, 14, 15 or many results the count is accurate. Arrow navigation stays in bounds. Filtering and reopening reset the window.
2. Keyboard and mouse can reach and run the last result beyond row fourteen. Committing unchanged text preserves the highlighted result.
3. Unavailable Unwrap remains searchable with the owner's explanation and next step. Enter and clicks leave edits, Undo and recent commands untouched. A valid selection allows a single execution.
4. Quick Favorites, recent ranking, shortcut labels and existing palette tests still work.

## Tests and checks to run
- Hub runs `BLENDITY_TEST_FILTER="command palette"`, editor and hci groups on Windows and Linux, then the joined chain and CI per ADR 0134.
- Hub runs editor stress with no new overlaps or problems. Check the fragment and HCI label audits locally.

## Risks and edge cases
The text field reports a change on Enter or click-away even for unchanged text. Popup height varies with scale. Avoid invisible selection, double dispatch and stale availability.

## Documentation to update
Add `changelog.d/0848-command-palette.md` and ADR 0192. Hub maintains the shared index.

## Outcome
The routes are `action:edit.palette` in `src/editor/keymap.cpp`, `command:palette` and `command:uv` in `src/editor/editor_commands.cpp`, and `window:UVEditor` in `src/editor/uv_editor.cpp`. The 0848 cases in `tests/test_editor.cpp` drive keyboard, pointer, recent ranking and the shared reason. The 0189 tests and the round 635 quality tests in `tests/test_hci.cpp` cover existing shortcuts and saved names.

The current owner check mirrors `Editor::uv_target` and the generated-mesh exclusion in `Editor::blockout_refuses_edit_mode`. Existing command validation and Blockout-specific advice remain in place. Other actions retain their existing behavior. Independent review approved the change. The three palette tests passed, including scrolling past result 14, blocked Enter and a single dispatch after selection. Check long reasons in a narrow detached window before wider adoption.
Local static checks passed on 2026-12-20. The fragment check found six applicable entries. The HCI label and consistency audits found zero issues and the Console audit stayed at the six-item baseline.

The Windows full-library and Linux dependency-free builds included the editor, tests and stress executable. The HCI, input and editor groups passed 2,411 / 283 / 5,197 checks on Windows and 2,406 / 283 / 5,193 on Linux. Windows quick editor stress completed 1,500 frames and 2,674 events with zero stale pictures, missed changes or crashes. Reproduce with the three groups and the editor section in stress/stress_main.cpp. No real-device latency or speedup claim.
