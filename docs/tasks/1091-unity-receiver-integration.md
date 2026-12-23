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

## Bulk integration amendment
Hub assignment against sender 1d61cbe49. Receive bounded 1074 chunks for ll125_assets and ll125_atlas, validate complete staged resources and current linked geometry before changing Unity, preserve native edits, support undo, acknowledge committed work and reject stale or interrupted data. Only offer routes exercised in isolated headless tests. No GPU or native builds.

### Bulk outcome
Unity 2022.3.22f1 Built-in passed 18 self-contained EditMode tests including the two bulk cases and interrupted TCP import. The two recorded-server tests passed separately. Unity 6000.6.7f1 URP passed all three targeted integration tests. A live native sender run remains with Hub. Both profiles offer the static handle route and non-directional identity-ST color atlas. The receiver refuses unsupported material channels, unresolved chart splits, changed placement, mismatched native resources and stale revisions. Undo reconciles the renderer and requires reconnect before more deltas. The receiver preserves legacy per-owner mesh GUIDs. Caches are session-local and native files are retained. No HDRP bulk offer or directional, mask, rendering, performance, player or real bake claim.

## Captured environment follow-up
Hub assigned the db998174b 40-case discrepancy to the Unity receiver. Validate the ten captured Unity world and owner-zero environment envelopes against the audit and other receiver paths. Map supported ambient gradients and flat colors to actual active-scene settings, preserve legacy fog and local overrides, reject unsupported modes, bad identity, stale or malformed records. Send applied only after checking native values. Exercise actual captured bytes and receipts plus negative and restoration paths in isolated headless Unity. No rendering or other bridge changes.
