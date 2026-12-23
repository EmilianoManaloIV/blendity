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

## Joined integration amendment
Hub approved 1091–1098 Unity package integration and dedicated tests at 48a814e1 in j1091. Verify an isolated package copy in a fresh Unity 2022.3 editor project under D:/blab/p125/s1091. Exercise real module dispatch, session changes, persisted mesh identity and local components. Fix compilation, wiring and test failures. Use batch mode without graphics. Exclude owner projects, publication, GPU results and native shared builds.

### Joined outcome
Unity 2022.3.22f1 EditMode passed 16 self-contained tests and both recorded server checks separately including Play. An isolated TCP test covers late translation, signed masks, interrupted binary imports, GUIDs and overrides, plural material receipts, selected transform proposal and response. All eight CPU checks and metadata passed. The real Blendity-driven test needs the joined sender. The headless probe forced an explicit null-device guard after a native render crash. Independent testing and review also prompted signed parsing, revision checks, local override protection, refresh and receipt fixes. Follow-up verification and profile logs are recorded in the Hub return.
