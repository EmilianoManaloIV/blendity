# 0834: Local network collaboration window

- **Status:** in review
- **Authorization:** Owner assignment for project workflow and architecture improvements, 2026-12-19.
- **Requirements:** R-01, R-07
- **Decisions:** ADR 0181
- **Implementation:** Dedicated workstream, separate test engineer and independent review. Hub joins shared files.
- **PR:** [#544](https://github.com/EmilianoManaloIV/blendity/pull/544)

## Goal
Host, discover and join LAN sessions and see connected peers in a dedicated dockable Network window directly from Window, without using a submenu.

## Scope
Reuse the existing worker, admission, identity and permissions. Provide refresh, connect, disconnect, copy and actionable status with usable sizes. Preserve all non-LAN controls. Keep unrelated tools and project data intact.

## Likely files
src/editor/collaboration_panel.cpp, modules.cpp, editor.h and dock routing, tests/test_collab*, docs/guides/collaboration.md. Coordinate editor entry points and Learn with the Hub.

## Acceptance criteria
1. Host, discover and join LAN sessions and see connected peers in a dedicated dockable Network window directly from Window, without using a submenu.
2. Reuse the existing worker, admission, identity and permissions. Provide refresh, connect, disconnect, copy and actionable status with usable sizes. Preserve all non-LAN controls.
3. Verify the actual dock, launch path, resize, host and join paths, close and reopen with one session, unavailable transport and applicable collaboration tests.

## Tests and checks to run
Verify the actual dock, launch path, resize, host and join paths, close and reopen with one session, unavailable transport and applicable collaboration tests. Run the affected groups and editor on Windows and Linux, the full suite in CI and relevant geometry stress with a baseline. Use disposable projects.

## Risks and edge cases
Hiding a panel does not silently drop a session. Protect authorization boundaries and offer a clear disconnect action.

## Documentation to update
ADR 0181, Learn, user instructions and changelog.d/0834-network-window.md with the README section under ADR 0123.

## Outcome
Window > Network opens a resizable dock backed by the existing collaboration worker. See [the collaboration guide](../guides/collaboration.md) and tests/test_collab_host_menu.cpp. The focused Windows run passed 34 checks with RTC, including two editors discovering, connecting with a passcode, closing and reopening the window without disconnecting, and explicitly disconnecting. The two instances shared one computer. Separate machines and the system clipboard were not exercised.

A departing peer could move Disconnect between mouse-down and mouse-up. The button now sits above the scroll area. The two-editor test holds the host button, disconnects the guest, waits until the host reports zero peers and releases at the original position. The Windows RTC collaboration suite passed 3,136 checks. Linux and Windows without RTC each passed 2,486 checks. Independent review approved the fixed header and cross-frame regression.
