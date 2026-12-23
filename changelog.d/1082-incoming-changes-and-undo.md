## 2026-12-22 (round 1082): Review incoming Live Link changes

**Asked:** Keep local changes safe when a peer proposes edits.

**Added (task 1082, ADR 0217)**
- Stage one proposal per peer, recheck selected fields and record an accepted transform batch as one editor Undo step. Require a live owned binding and a successful journal callback before scene changes.

**Checked:** Partial source inventory and independent source review. Native tests, stress and connected editor checks await Hub integration.

<!-- docs/ARCHITECTURE.md -->
after: | `UndoState` snapshots
| `ll125::IncomingChanges` | Field revisions and one reversible incoming batch per peer. The transform adapter uses managed identity records and a caller-supplied transaction journal. | Editor Undo | Live Link review |
