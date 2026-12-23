# 1088: Incoming changes review

- **Status:** approved for dispatch
- **Authorization:** 1.2.5 owner plan, round 1088 at 439a18a3
- **Requirements:** R-01, R-06, R-07, Q-03 through Q-06
- **Decisions:** ADR 0055, 0086, 0123, 0134 and proposed 0217 (1069)
- **Implementation:** implementer
- **PR:** Hub integration

## Goal
Review incoming property changes in Window > Live Link and keep local work on conflicts.

## Scope
- In: project policy, stop, before and after values, selective approval, rejection, session history and Undo guidance.
- Out: transport, validation and atomic scene writes (1069 and 1082), workspace and command dispatch (1083). Preserve snapshot import for older peers.

## Likely files
- src/editor/ll125/ll125_review_ui.{h,cpp}, src/editor/snapshot_ui.cpp if needed
- tests/ll125/test_1088.cpp

## Acceptance criteria
1. Choose two transforms and leave a material unchecked. Submit one batch with one Undo step and report its result.
2. Show conflicts and allow keeping local values. Never silently apply deletes, unsupported topology, overrides or stale selections.
3. Stop disables reverse editing. Project changes cannot reuse approval. Bound review work and history.

## Tests and checks to run
- Unit group ll125_1088 plus editor and Live Link on joined Windows and Linux, full CI via Hub.
- Stress editor and responsiveness via Hub. Exercise conflict, rejection, undo and reconnect per layer 4.

## Risks and edge cases
Peer reconnects, simultaneous property updates, long labels, stale selections, unrelated projects and Play mode.

## Documentation to update
changelog.d/1088-incoming-changes-review.md

## Outcome
Panel implemented. Joined acceptance remains open.
## Verification to date

- Base 439a18a3. The panel delegates approval and Undo to 1082 IncomingChanges (f47f601b) using the 1069 proposal contract (8b3f9f2e). Project policy and the last 16 decisions last for the active project session. No snapshot import changes.
- Independent test engineer wrote seven tests in tests/ll125/test_1088.cpp. They include panel pointer events and a simulated mixed-property adapter. Native execution awaits Hub. The separate Python fixture oracle checked indices 0 and 2, stale revision and empty selection. It does not execute the C++.
- Changelog validation, 1123 partial inventory and staged whitespace checks passed. The 1083 workspace source calls draw_review. The 1071 sample reports the missing reverse channel. Hub needs to bind set_review_provider, enforce Play and session gating even when hidden, supply durable receipts, and verify real mixed-property support. The current incoming_transforms adapter rejects material rows. Learn and command registration are outside the assigned files.
- Joined ll125_1088, editor, recovery and cross-platform suites are outstanding. Use the Hub handoff for review evidence and source hashes.
- Review follow-up clears selections after lost authority, caps simultaneous editing peers at 16 and identifies the first stale property in history. The inbox refuses stale proposals at intake. A staged proposal that becomes stale can still be rejected explicitly.
