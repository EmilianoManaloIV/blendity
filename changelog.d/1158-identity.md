## 2026-12-25 (round 1158): Stable Live Link placement and asset identities

**Asked:** Preserve Live Link placement identity through rename, duplication and asset relinking.

**Added:** Scope each persistent placement and component by project, branch and scene. Reserve duplicate IDs durably, and reuse existing producer identity tokens through a negotiated adapter. Persist removed object allocation floors and native material identities in Blendity files.

**Checked:** Focused token, scope, duplication, reopening and legacy compatibility fixtures. Joined sender and receiver checks are tracked by the hub.

<!-- docs/ARCHITECTURE.md -->
after: | `net::Server`, `LineClient`
| `Target`, `route_key`, `PlacementIds` (`editor/artist126/identity/a126_identity.h`) | Scoped Live Link routes and durable placement ID reservations (task 1158, ADR 0221) |
