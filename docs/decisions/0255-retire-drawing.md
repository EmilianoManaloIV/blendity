# 0255 Retire the 2D Drawing editor
- **Status:** accepted
- **Date:** 2026-12-31
- **Requirements:** [R-15](../requirements.md), [1690](../tasks/1690-docks.md), [1691](../tasks/1691-board.md), [1692](../tasks/1692-sketch.md)

## Context
The owner asked to remove Drawing. Project files can contain scene sketches and existing Board and Sequencer references still depend on the paper format.

## Decision
Keep window IDs and serialization stable. Allow read-only legacy art for Board and Sequencer. Remove 2D authoring surfaces, including Scene overlays. Keep 3D construction, texture paint and research references. This supersedes ADR 0187 for editing. No legacy data deletion or migration writes.

## Consequences
Existing drawings remain available as saved data. Use the original editor on a copy to edit them. The editor still links the compatibility renderer for thumbnails and exports.
