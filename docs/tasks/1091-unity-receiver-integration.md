# 1091: Unity receiver integration

- **Status:** approved for dispatch
- **Authorization:** owner-approved 1.2.5 plan, Hub brief 1091
- **Requirements:** R-05, R-06, R-10, R-11, Q-03 through Q-06
- **Decisions:** ADR 0055, 0086, 0178, 0183
- **Implementation:** Unity receiver worker at 439a18a3
- **PR:** Hub integration

## Goal
Connect Unity with an accurate pipeline and bounded capabilities. Resume safely after Play, scene changes and interrupted imports.

## Scope
Handle connection state, offer and session validation, staged messages and editor callbacks. Keep legacy imports, mesh identity, user components and lighting policy. Feature-specific edits and Undo belong to their modules.

## Likely files
Unity Editor LiveLinkClient, LiveLinkStream, LiveLinkApplier and LiveLinkWindow, Hub-assigned LiveLinkDiscovery version, tools/ll125/tests/1091.

## Acceptance criteria
1. Preserve old hello fields and legacy messages. Only dispatch supported complete messages on the current binding.
2. Drop incomplete work on disconnect and refresh offers after pipeline changes. Suspend writes during Play.
3. Reconnect in a copy and check stable GUIDs and user components.

## Tests and checks to run
Exercise valid and invalid framing, interruption and fresh session recovery. Hub Unity slot for real reconnect, Play, pipeline switch, responsiveness and joined module regression.

## Risks and edge cases
Late announcement, disabled domain reload, additive scenes, stale chunks and interrupted assets. Keep editor pump budget and avoid project setting changes.

## Documentation to update
changelog.d/1091-unity-receiver-integration.md

## Outcome
Standalone tools/ll125/tests/1091/check.ps1 passed 19 checks including legacy hello, wrong binding, feature mismatch, interrupted staging, CRC, RLE and recovery. Isolated Roslyn compilation passed against Unity 2022.3.22f1 assemblies. Independent testing identified invalid chunk reservation and additive scene selection. Both were corrected. Independent review prompted feature/type checks and a clearer initialization error. Hub still needs joined Play and pipeline changes, GUID, component retention, timing, sender acknowledgement and CI evidence. No Unity editor run or installation.
