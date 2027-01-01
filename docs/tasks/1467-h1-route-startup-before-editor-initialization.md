# 1467: Route startup before editor initialization

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task H1 for local implementation. Hub approved H8 child handoff follow-up and review finding 9.
- **Requirements:** R-01, R-07, Q-03
- **Decisions:** ADR 0184
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Show Projects before constructing the editor so launch and cancellation leave project files and Live Link alone.

## Scope
- In scope for H1 is the behavior below. Dependencies include C1.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/app/main.cpp, src/app/startup_route.h, src/editor/editor.cpp (initial picker only), tests/test_startup_route.cpp. Finding 9 also covers src/editor/hub_open.cpp, src/editor/hub_shell.cpp and their tests. Hub registers the tests. U1 owns the Projects window and H8 resolves direct targets.

## Acceptance criteria
1. Ordinary launch opens Projects without creating folders, opening a scene or starting Live Link. Headless tests and command-line checks still run directly.
2. Cancel and external launches return without initializing an editor. Invalid or missing targets never fall through to a default project.
3. Pass a validated project and optional scene to one editor, keeping layout and scale and suppressing a second picker.
4. Accept one --editor-handoff only with an explicit --project and without --project-home. Resolve directly through H8 and omit the marker from editor arguments.
5. Carry layout and scale through Projects, direct prompts and preferred editor launches. Verify both in the captured child arguments and after replay.

## Tests and checks to run
Run filter 1467 and editor on Windows and Linux under Hub coordination. In scratch verify Projects, cancel, validated launch and automated checks. No geometry changes or relevant stress sections.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1467-h1-route-startup-before-editor-initialization.md

## Outcome
Implemented startup::route before ordinary Editor construction in src/app/main.cpp. Editor::init no longer schedules a second picker. Eight tests in tests/test_startup_route.cpp cover cancellation, replacement of stale paths, direct and external opens, invalid inputs, failed reopen and child handoffs. Static comparison against H8 dispatch_installed and dispatch_target confirmed matching marker and guard order. H8 child replay still needs a joined run. Static comparison against 5e67f8624 confirmed the headless function and main through the windowed check are unchanged. git diff --check and py -B tools/dev/changelog.py check passed (471 fragments). Pending joined U1/H8 linkage, test registration and Hub-scheduled Windows and Linux runs. See C:/blab/p127/returns/H1.md. Finding 9 adds layout propagation in Request, Page::open, open_target and dispatch_installed. The shell click and preferred editor replay tests await a joined run. See C:/blab/p127/returns/H1-fix.md.