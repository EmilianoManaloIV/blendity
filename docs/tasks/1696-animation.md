# 1696 Animation Preview should preserve saved status
- **Status:** in review
- **Authorization:** Owner requested broad editor audit and fixes, local only.
- **Requirements:** Q-05
- **Decisions:** existing scene dirty and preview contract
- **Implementation:** Implementer
- **PR:** withheld

## Goal
In Mouse1696/Arcade, clicking Animation Preview, scrubbing the Utah Teapot to 30 and stopping restored the pose but left an unsaved star. Preserve the original saved status and real edits.

## Scope
|Owner|Files|
|---|---|
|Implementation|src/editor/animation_window.cpp, tests/test_animation.cpp, this spec, changelog.d/1696-animation.md|
|Hub|build and desktop replay|

Disjoint from 1694 and 1695. No new data model.

## Acceptance criteria
1. Starting, scrubbing and stopping Preview on a saved clip shows the animated pose and restores the original pose without a dirty scene, history step or save prompt.
2. Previously dirty scenes stay dirty. Real edits while previewing still count. Never blanket-clear dirty state.
3. Check clip editing and recording for implicit reliance on preview dirty flags. Keep existing behavior for edits.

## Tests
Named 1696 tests including mouse interactions and focused animation regressions in isolated scratch projects. No geometry changes.

## Documentation to update
Round fragment and evidence.

## Outcome
In C:/bd127, Editor::anim_apply and Editor::anim_set_preview request a redraw without setting scene_dirty_. Editor::anim_edit_keys calls mark_changed, which sets the flag and invokes anim_record_changes for recorded motion. The new tests_animation_1696 in tests/test_animation.cpp exercises the Preview button and ruler, prior edits, direct key insertion and Record. The hub owns builds, test results, desktop replay and independent review.
Windows Full (2261 checks), Lite (2260 checks) and WSL Linux passed eight filtered runs in verification/audit1650/*97.log. First loopback packet confirmed saved pose while previewing and scene bytes were unchanged after stopping. Does not establish native engine behavior or absence of later redundant packets.
Independent review98 approved. Final combined verification in local-build/verification/audit1650/*98.log passed all eight filters on Full (2254 checks), Lite (2253) and WSL Linux. Focused results only.
Installed Full, Mouse1696/Arcade. Both Animation and Sequencer Preview showed Y=0.572 at frame 30, restored Y=0 on exit, kept the title clean and closed without prompting. Scene SHA256 unchanged A77EB3E1EEA02FBB96DD587E8AA0AF1852DF8E12A5ADA24F7DC299CF9AED807F.
