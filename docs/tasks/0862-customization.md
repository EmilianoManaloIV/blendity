# 0862: Customization and workspace continuity

- **Status:** in review
- **Authorization:** Hub assignment under the owner-approved Studio plan
- **Requirements:** R-01, R-07, R-14, U-03, U-07
- **Decisions:** ADR 0056, ADR 0069, ADR 0073, ADR 0191, ADR 0192
- **Implementation:** assigned worker with joined verification and independent review through the Hub
- **PR:** [#548](https://github.com/EmilianoManaloIV/blendity/pull/548)

## Goal
Identify the target of a custom control, keep personal tools reachable and preserve customized workspaces across restarts and legacy layout imports.

## Scope
- In scope are My Tools, custom panels, the Wheel, shortcuts, workspace persistence, secondary windows and reconciliation with the 0846 registry.
- Exclude layout format changes, installs, owner preferences and automatic migration of user files.

## Likely files
- src/editor/modules.cpp, quick_menu.cpp, keymap.cpp, workspaces.cpp, editor_windows.cpp and the My Tools owner
- tests/test_editor.cpp, tests/test_input.cpp or relevant existing groups

## Acceptance criteria
1. A saved custom panel, Wheel item and shortcut still identify and invoke their intended tool after restart.
2. Saved workspaces and detached windows restore to the correct windows. Legacy layouts do not silently retarget a window or erase personal tool preferences.
3. Check the remaining registered window IDs against 0846 with evidence and explicit limits.

## Tests and checks to run
- Hub runs the 0862 filter, affected editor, HCI and input groups on Windows and Linux, editor stress and full CI per ADR 0134.
- Check source consistency, shortcuts, fragments and whitespace in this checkout. Hub regenerates the inventory.

## Risks and edge cases
Missing commands, long titles, duplicate panels, retired IDs, secondary window geometry and stale preferences.

## Documentation to update
- Changelog fragment with README and usability notes. Link inventory evidence by stable ID.

## Outcome
Prepared for independent review and Hub verification. No runtime results claimed.

## Using My Tools
Use Window > My Tools. If the tabs exceed the available width, use the previous and next buttons beside the current name. Hover the name for its position. Right-click to rename or delete it. Use + to make another panel. The active panel name is saved in personal preferences. Older preferences open the first panel. A layout-only import that leaves no valid main tab is refused. Return a detached tab to the main window or choose a different layout.

## Evidence
- src/editor/custom_panels.cpp draw_my_tools_window and draw_panel_grid keep the active name visible, give each panel its own scroll state, show bound action chords in hints and use palette_availability from src/editor/command_palette.cpp. panel_run retains dispatch-time checks. The personal setting active_panel is read after the panel list in src/editor/editor.cpp load_prefs and written in save_prefs.
- src/editor/custom_panels.cpp ui_file_command checks that a main tab survives the detached-window and retired-Research rules in src/editor/editor.cpp dock_reset. src/editor/editor_windows.cpp restore_windows owns the secondary trees. No change to dock syntax, .blendity-ui fields or execution trust.
- Compared kModules in src/editor/modules.cpp with docs/audits/0846-studio.tsv by stable IDs. All 28 window IDs and 27 detached IDs match. The retired window:Research retains a reserved slot. Check window:MyTools, detached:MyTools, action:menu.wheel, command:layout, command:panel, command:shortcut, command:ui and command:wheel. The registry comparison checks identity only.
- tests/test_input.cpp tests_round251 adds three 0862 cases. Use fresh headless Editor instances and scratch preference files, invoke a panel, a shortcut and a Wheel command, restore a secondary window, load a legacy dock and preserve all existing module slots. Hub should additionally check native restart, physical monitor placement and narrow docks on Windows and Linux. No visual or physical restart verdict here.
