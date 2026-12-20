# 0181: Local network collaboration window

- **Status:** accepted
- **Date:** 2026-12-19
- **Requirements:** R-01, R-07

## Context
Host, discover and join LAN sessions and see connected peers in a dedicated dockable Network window directly from Window, without using a submenu.

## Decision
Keep a single collaboration worker and session per editor. Add a docked view of it with an explicit registry entry.

## Consequences
Hiding a panel does not silently drop a session. Protect authorization boundaries and offer a clear disconnect action.
