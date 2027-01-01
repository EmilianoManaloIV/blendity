## 2026-12-28 (round 1462): Keep the latest confirmed change through replay

**Asked:** Prevent repeated or late revisions from replacing a newer confirmed result.

**Added (task 1462)**
- A per-stream journal checks revisions and content identities before a transaction. It retains the previous confirmed change for recovery and advances only on success.

**Checked:** Added four revision journal tests. Native execution awaits Hub registration and a build slot.

<!-- docs/ARCHITECTURE.md -->
after: | `collab::PeerProject` and `EditorCollaboration`
| `RevisionJournal` in `core/revision_journal.h` | Gate transactions by stream, revision and content identity and retain the previous confirmed change for recovery | Task 1462 |
