# 0846: Studio interaction inventory

- **Status:** in review
- **Authorization:** Owner-approved Studio plan, assigned by Hub for a static baseline before 0847 and 0848.
- **Requirements:** R-01, R-07
- **Decisions:** ADR 0073, ADR 0056, ADR 0123. No new decision needed.
- **Implementation:** assigned baseline worker. Hub owns live verification and independent review.
- **PR:** pending Hub integration

## Goal
Give each editor surface and registered action a stable reference for comparing what users can reach with the tests and observations available.

## Scope
- In scope are window modules, console catalogue and dispatch, keymap actions and bindings, dialogs, project Hub and detached windows.
- Outside scope are product changes, live measurements, user files and publication.

## Likely files
- tools/studio_inventory.py, tools/test_studio_inventory.py, docs/audits/0846-studio.tsv and changelog.d/0846-studio.md.

## Acceptance criteria
1. Account for all 27 active window kinds, retired Research in its original slot and each active kind's detached behavior.
2. Give each entry a unique stable ID, label, source owner, input routes, state scope, test candidates and missing evidence. Include unbound actions and mismatches between catalogue and dispatch.
3. Reproduce the frozen baseline on its source revision. Check completeness independently against the registrations and never interpret a test reference as a passing run.

## Tests and checks to run
- Unit checks with Python, regenerate and compare TSV, run the existing coverage map and changelog check.
- No native change. Hub owns editor, live HCI sweep and joined verification. No stress measurements in this assignment.

## Risks and edge cases
- Cached dock indices, retired windows, aliases, disabled actions, conditional dialogs and per-window input ownership can mislead a text scan. Keep unresolved evidence explicit.

## Documentation to update
- Frozen TSV and usage notes, changelog fragment with tools documentation.

## Outcome
The [frozen inventory](../audits/0846-studio.tsv) records editor source at db082145f898d3f8471d98742c5fa4f6f972e68e. No editor source changed here. The independent 0847 test addition at 82831b7c appends cases after the tests referenced here.

Run `py -3 -B tools/studio_inventory.py` to print UTF-8 TSV and append `--check` to check that revision against the snapshot. Later edits can shift line references. Compare by ID on those revisions, keeping the historical TSV unchanged. Run `py -3 -B tools/test_studio_inventory.py` for the four independent registration, schema, window and dialog checks.

| ID prefix | Rows | Source and coverage boundary |
|---|---:|---|
| window | 28 | src/editor/modules.cpp kModules and editor.cpp draw_window_kind. 27 active kinds plus retired Research at index 7. dock_open redirects the old ID to Learn references. |
| detached | 27 | editor_windows.cpp draw_tab_menu_windows and editor.h can_duplicate. Only Scene, Game and Inspector advertise a second instance. |
| action | 140 | keymap.cpp shortcut_actions and keymap_preset. The chord examples combine declarations across presets including the numbered window loop. Eleven registrations have no nonempty literal chord in this scan. User overrides, context and effective preset precedence require live input. |
| command | 237 | editor_commands.cpp kConsoleCommands has 235 unique verbs. run_console_command also dispatches blender and collaboration outside that list. Delegated sketch handlers and round367_command remain included. |
| palette | 32 | command_palette.cpp kCurated and kViewportQuality. Generated entries refer back to the window and action IDs. Dynamic user commands, workspace instances and generated Create items are outside this static catalogue. |
| dialog | 27 | editor.h Dialog and editor.cpp draw_dialogs cover 24 cases excluding None. Save Layout, Delete Layout and Board Export have separate popup owners. |
| picker | 22 | Editor calls to pick_open_path, pick_save_path and pick_folder including reusable path fields. A call with a conditional title has one row. |
| hub | 15 | project_home.cpp draw_bookmarks and draw_project_home. Context-dependent pairs such as Pin and Unpin share an ID. |

The seven columns distinguish the route ID and label, source owner, possible inputs, affected state domain, candidate fixture and evidence still needed. Static owners point to a registry, dispatch branch or handler. The first literal test reference is a lead for inspection only. A shared reference can cover just the containing surface or common mechanism. The Manual opens an external browser. No per-row behavior pass is inferred. Nested arguments, all individual widgets, generated menus and every state combination remain outside this count. In particular, tests/test_hci.cpp skips dialogs that close on setup at line 311.

The Hub's scratch receipt at C:/blab/baseline846/results.log records seven checks passed over 2,188 screens in 12 configurations. The adjacent report.log shows 14,214 small-handle observations across X, Y and Z at 10 by 20 pixels. These are three distinct controls. The raw sweep.json SHA-256 is 01301a21f7f8cffbefe811e1d5177773fac4139ddb5256a89190534f07ebb8ef. See tests/test_hci.cpp live sweep and tools/test_coverage_map.py for the separate runtime and static methods. The four inventory tests passed and the TSV matched on regeneration. The existing coverage map reported 400 required entries with no empty row, 219 widgets and 172 without label-driven evidence across 4,198 indexed cases. The changelog check found six applicable fragments. Independent review confirmed the inventory and sweep hashes. The integrated inventory updates source line numbers only.
