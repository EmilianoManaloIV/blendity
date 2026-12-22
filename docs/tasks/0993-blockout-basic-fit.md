# 0993 — Fit simple boxes to a complete Blockout

- **Authorization** The owner requested simple colliders for multiple Blockout components and groups after the two-room example failed.
- **Requirements** R-01, R-02, Q-03. Related decisions ADR 0196 and ADR 0204.

## Reproduction and scope

Select the Blockout result of two adjacent enclosed box rooms with an opening. Basic rejects overlapping shell bounds. Architecture reports that the walls must be split. Test Basic on the live result and the unedited bake. Use one bounded cell sweep over the complete orthogonal boundary when shells nest. Validate alternating entrances and exits before emitting only occupied cells. Never infer independent solids from room air. Keep non-Blockout and ambiguous inputs conservative. Keep the existing part limit, manual edits, stale checks and explicit application.

## Acceptance

- The documented room pair yields boxes on the outer walls, floor and lintel, leaving both rooms and the shared opening clear. Confirm the same after Bake, Apply, save and reload. Undo removes the component.
- Refuse an inadequate limit without mutating the scene. Never approximate a nested sloping shell as a filled room.
- Run grouped-selection tests (0991), Architecture tests (0990), cross-feature tests (0992), and broader physics, Blockout and editor tests. Check that installed UI refusals are visible and explain how to proceed.
