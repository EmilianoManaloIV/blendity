# 1264: Editor layout and keyboard access

- **Status:** in progress, awaiting joined verification
- **Authorization:** Owner-approved 1.2.6 plan, Hub wiring 1264 for 081-084 and 087-088.
- **Requirements:** R-07, R-08, U-02, U-04
- **Decisions:** ADR 0145 and 0191. No new architecture.
- **Implementation:** Hub UI integration worker
- **PR:** Pending joined Hub verification

## Goal
Let artists arrange Lighting and Materials actions per workspace and safely operate changing controls from the keyboard.

## Scope
Connect the interface producer to local settings, existing actions and Learn. Keep Modeling's placement switches and declarations. Leave Git, transport and project settings to their owners.

## Likely files
src/editor/editor.h and editor.cpp, workspaces.cpp, panels.cpp, material_window.cpp, livelink_window.cpp, toasts.cpp, ui_pickers.cpp, lessons.cpp, ui.h and ui.cpp, artist126/interface/a126_interface_panel.cpp. Focused tests under tests/artist126.

## Acceptance criteria
1. Lighting and selected material panels invoke existing commands, keep disabled reasons visible and expose Simple, Advanced, details and customization independent of dock width.
2. Store mode and layout in local workspace settings. Preserve unreadable data until explicit reset, roll back failed layout edits and isolate workspaces.
3. Focus follows stable actions across reorder. Enter cannot trigger a replacement at the previous position. Inspector fold, Bake, Copy, toast fixes and Live Link start/stop retain their existing actions with keyboard help.
4. Teach customization and selection-aware Modeling search. Avoid duplicate placement switches.

## Tests and checks to run
Run focused CPU interface tests, check production wiring and isolated Windows Clang syntax, fragment and diff checks. Hub runs joined editor tests, editor stress, restart and interactive checks across themes, scales and keymaps.

## Risks and edge cases
Changing selection, disabled actions, narrow docks, malformed preferences, scrolling and pointer release during reorder.

## Documentation to update
changelog.d/1264-editor-layout.md and Learn lessons.

## Outcome
Independent test engineer added six production source checks, all passing. The focused
Windows CPU interface suite passed 1,638 checks. A scratch test passed 19 assertions
round-tripping WorkspaceLayout through the real local Store, including reset and
project isolation. Ten changed C++ units passed isolated Clang syntax checks with
producer headers overlaid. Independent review approved and noted toast expiry during
keyboard reading. Focus now refreshes that timer like pointer hover. Clang rechecked
toasts.cpp and all six source checks passed again. Modeling 1b726c8f8 supplies all
three placement switches. Hub still needs to register the interface suite, run the
joined editor and stress checks, verify restart, and record CI and publication.
