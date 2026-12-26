## 2026-12-25 (round 1160): Live Link rejects late revisions after deletion

**Asked:** Keep previews, final results and deletion ordered through reconnects.

**Added:** Negotiate the scoped revision envelope, retain the last complete result, and persist native transaction receipts through an append-only journal. Object-wide delete and restore fence all component updates. Reconnection discards preview overlays and retains their ordering fences.

**Checked:** Focused wire, cancellation, stale replay, transaction failure, journal truncation and reconnect fixtures. Joined sender and receiver checks are tracked by the hub.

<!-- docs/ARCHITECTURE.md -->
after: | `net::Server`, `LineClient`
| `RevisionStore` (`editor/artist126/identity/a126_identity_revision.h`) | Negotiated Live Link ordering, durable native transaction receipts and deletion barriers (task 1160, ADR 0221) |
