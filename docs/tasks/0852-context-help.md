# 0852: Open Learn for the current task

- **Status:** in review
- **Authorization:** Owner-approved Studio plan, assigned through Hub
- **Requirements:** R-01, R-07, R-08, U-03
- **Decisions:** ADR 0060, ADR 0191, ADR 0192
- **Implementation:** assigned editor worker, joined checks and review coordinated by Hub
- **PR:** pending Hub integration

## Goal
Open the relevant lesson from the user's bound Learn command or the question mark. Keep the reason an action is unavailable readable by keyboard even when jobs use the status bar.

## Scope
- Include panel and tool context, Blockout handles, stable lesson identifiers and keyboard explanations.
- Preserve keymap identity, existing lesson ordering, progress and action validation. Exclude user profile or installation changes.

## Likely files
- src/editor/hints.cpp, lessons.cpp, learn.h, keymap.cpp, command_palette.cpp, editor.cpp and closely related declarations.
- tests/test_hci.cpp for focused integration checks.

## Acceptance criteria
1. Remap Learn, invoke it while resizing a Blockout handle and verify its lesson without changing the edit.
2. Keyboard focus selects the matching panel topic. Job text and hidden status hints cannot redirect it. The question mark shares the same lesson resolver.
3. A keyboard user can read a disabled action's reason and next step with no hover or status room.
4. Existing lessons retain their progress and index. Topic lookup survives title edits.

## Tests and checks to run
- Hub runs the 0852: filter and HCI, input and editor groups on Windows and Linux, then editor stress and CI per ADR 0134.
- Check the HCI audits, fragment and whitespace locally. No local build or launch.

## Risks and edge cases
- Interaction priority, focus in another panel, narrow windows, detached views, remapped keys, typing, modal tools and unavailable actions.

## Documentation to update
- Learn and changelog.d/0852-context-help.md with README and usability guidance.

## Outcome
Source checks compared the existing ordered titles with HEAD at e21a83de, found 65 unchanged positions and 65 distinct identifiers, and confirmed the 33 keys used in panel and tool mappings resolve. All 27 active window kinds have a route. Retired Research remains outside the mapping.

## Source references
- src/editor/learn.h (Lesson::id), src/editor/lessons.cpp (kLessons and lesson_index) and src/editor/learn.cpp (draw_learn). Lesson indices and progress remain as before. Only the topic resolver uses the new identifiers.
- src/editor/hints.cpp (hint_lesson and open_hint_lesson), src/editor/modules.cpp (kModules), src/editor/keymap.cpp (run_action and handle_shortcuts), src/editor/command_palette.cpp (draw_statusbar_hint) and src/editor/editor.cpp (Help menu and Learn button). Relevant controls use a topic, other controls use their dock pane. With no focused control, a Scene tool or the panel under the pointer supplies context. Background jobs do not replace the current topic.
- src/editor/workspaces.cpp (Default layout) places Learn in the Scene tab group. src/editor/blockout_handles.cpp (blockout_drag_update) needs that view for release and Escape. The shortcut therefore sets the lesson now, shows handle instructions and waits for the gesture to finish before changing tabs. Typing, shortcut capture and other running operators keep their input guards.
- src/editor/ui.cpp (note_lesson, focused_lesson, keyboard_help, tooltip and draw_tooltip), src/editor/uv_editor.cpp (unwrap_availability) and src/editor/command_palette.cpp (Quick Favorites) attach the UV topic to the actual focus stop and place its reason next to the control. A popup body runs after shortcut dispatch, so a still-focused popup row may contribute its previous frame's topic. Action availability remains checked by its owner.
- tests/test_blockout.cpp exercises the real projected box handle using the existing r479 setup. tests/test_hci.cpp covers stable IDs, F6 and remapped Learn, no selection, both hover draw orders and Quick Favorites using a held PackageJob from the same family as tests/test_assets.cpp. The job is a deterministic test double for tray occupancy. No actual package import is required.

## Independent fixture
1. Use scratch preferences and project. Bind Learn Window to F7. In Default, resize a Blockout box from the positive X handle. While holding it, press F7. The preview must appear without a tab switch. Release to complete one undoable resize. Repeat and cancel with Escape for no change. Both routes end on the Blockout lesson.
2. Place keyboard focus on an Inspector button with F6, move the pointer to Scene and press the bound Learn key. Check the objects lesson. With no selection, point at UV Editor and press it again for UV Mapping. Repeat with a detached UV Editor. Check that typing in a text field does not open Learn.
3. With a job visible, Brief tooltips on and Status hints off, tab to a disabled Unwrap in Quick Favorites without hovering it. Check the reason and next step. Leave the pointer over unrelated help for a second and verify the explanation remains. Open Learn and check UV Mapping without a command, undo or cancellation. Recheck the existing task 0270 Sculpting question mark route.
4. Run the 0852: filter in blockout and hci, followed by those groups, input and editor. Report the exact joined revision, results and any outstanding platform checks.

### Joined verification

The HCI and Blockout tests exercised focused help, the remapped shortcut and drag completion. The keyboard explanation stays visible while the pointer rests on another widget.

Independent source review approved the corrected changes. See [0849](0849-personal-guidance.md#joined-verification) for the platform totals, test order and stress results.
