## 2026-12-28 (round 1478): Verified local Live Link mesh backups

**Asked:** Retain completed mesh changes outside imported assets without duplicating identical payloads.

**Added (task 1478, ADRs 0221 and 0230)**
- LinkHistory stores one SHA-256 payload per distinct byte sequence in a dedicated cache. It verifies the index and selected bytes before returning a snapshot and tracks last use for retention.

- The paired static mesh worker backs up the previous source GLB before sending changed geometry. A failed backup can retry or offer the configured choices. Recovery can browse and download the same project cache.

- Check the whole mesh batch before releasing a paused sync. Keep dependent levels behind their accepted base and exclude superseded sends from the next backup. Per-source counts and frozen placements constrain retention.

**Checked:** Added scratch tests for reopen, replay, shared expiry, invalid roots, corruption, missing files, scoped recovery and stale prompt answers. Added 200-wall session and socket regressions, including a failed last backup, plus cancellation, cache switching and frozen retention cases. Shared wiring passed patch applicability checks. Joined Windows and Linux runs await Hub registration and a build slot. No geometry or timed stress applies.

<!-- docs/ARCHITECTURE.md -->
after: | `core/collab_store.*`
| `core/link_history.*` | Verified mesh history with shared payloads and access order per cache | Live Link recovery | Completed changes (task 1478) |
