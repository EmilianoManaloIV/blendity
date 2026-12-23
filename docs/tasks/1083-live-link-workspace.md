# 1083: Live Link workspace

- **Status:** approved for dispatch
- **Authorization:** owner's 1.2.5 plan, Hub brief 1083 at 439a18a3
- **Requirements:** R-01 dock, R-06 preserve file workflows, R-07 keyboard and console, Q-03 tests, Q-04/Q-06 responsiveness, Q-05 no scene edits
- **Decisions:** ADR 0055, 0086, 0123, 0134 and 1063 session contract
- **Implementation:** 1083 worker
- **PR:** Hub integration

## Goal
Inspect four destination applications during transfer and reconnect local bridges explicitly.

## Scope
- In: Window > Live Link, active application, visible status, keyboard commands and hooks for sibling panels.
- Out: changing negotiation, transport, install behavior, receiver data or persisted settings formats.

## Likely files
- src/editor/livelink_window.cpp, editor.h, editor_commands.cpp, command_palette.cpp and ll125/ll125_workspace.*
- tests/ll125/test_1083.cpp

## Acceptance criteria
1. Unity, Unreal, Godot and Blender stay visible even offline. Show connection, reported version, pending work and errors or explicit unknowns. Preserve unnamed and legacy peers.
2. Switching focus during sync keeps each application's status separate and leaves settings and scene untouched. Reject invalid targets. Disconnect clears stale data and reconnect refreshes it.
3. Expose actions by keyboard at narrow and wide widths. Label any server-wide restart explicitly. Preserve discovery, install, autostart and port controls.

## Tests and checks to run
- Unit group ll125_1083 with 1123 registration, Editor and Live Link groups on joined Windows and Linux builds.
- Hub editor and responsiveness stress, 1137 narrow/wide, DPI and keyboard journey with four receivers. Verify 1084 through 1090 together.

## Risks and edge cases
Multiple clients per application, malformed offers, late hello, port failure, queued work without receiver acknowledgement and clipping at high DPI.

## Documentation to update
changelog.d/1083-live-link-workspace.md and README section. Coordinate Learn with 1140.

## Outcome
Implemented the application cards, keyboard navigation, listener restart and optional panel hooks.
The sender exposes aggregate bytes and connection drops. Per-session counters, preset identity,
diagnostics and receiver errors still require a sender binding. The monitor shows unavailable
controls. Bake inspection supports Reveal only, showing the active object above 16 selections.
Incoming review needs its provider and comparison needs prepared images.

Independent tests cover legacy clients, listener failure, invalid selection, keyboard visibility and
reconnect. Static review found stale session state and a missing visibility assertion. Both were
fixed and rechecked. Changelog validation passed. The Hub owns joined builds, execution of
ll125_1083, regression groups, editor stress, simultaneous peers, high DPI and CI.
