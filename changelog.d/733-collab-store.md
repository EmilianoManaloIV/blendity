## 2026-12-12 (round 733): Durable offline project revisions

**Asked:** Keep independent project edits and recover each original when collaborators change the same value.

**Added (task 0733, ADR 0167)**

- Store exact record bytes in SHA-256 addressed blobs and retain parent-linked revisions. A local merge previews independent edits, reconciles disjoint Markdown lines in notes and docs, and records explicit choices for conflicting values.

**Checked:** See the focused storage workflows and verification evidence in task 0733.

<!-- docs/ARCHITECTURE.md -->
after: | `editor/assets.cpp`
| `core/collab_store.*` | Durable local revision DAG, SHA-256 blobs and offline record and Markdown merge | Project collaboration | Shared project revisions (task 0733) |
