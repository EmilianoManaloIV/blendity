## 2026-12-22 (round 1069): Review Live Link return edits by field

**Asked:** Keep local work safe while accepting compatible changes from connected projects.

**Changed (task 1069, ADR 0217)**
- Added the opt-in decision contract for one reversible batch. A competing edit to the same field blocks the batch, while unrelated fields can still merge. Receipts carry no scene changes.

**Checked:** Added CPU cases in ll125_1069. Joined editor, receiver and platform checks remain with Hub.

<!-- docs/ARCHITECTURE.md -->
after: | `Snapshot`, `read_snapshot`, `snapshot_light`
| `evaluate_edit` (`scene/ll125/ll125_edits.cpp`) | Checks per-peer authority and field revisions, returning a single reversible batch for the editor to commit (round 1069, ADR 0217). |
