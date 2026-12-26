## 2026-12-26 (round 1194): Restore generated assets from Recovery

**Asked:** Restore generated assets with their references and configure how long Recovery keeps them.

**Changed (task 1194, ADR 0230)**
- Restore verified assets to the original content path with their engine identity and renewed catalog references intact. A conflicting path or refused native transaction leaves the asset in Recovery.
- Keep recovered assets for seven days by default and apply the current project setting at each expiry pass. Require a complete matching sync, an eligible UTC age and fresh proof of ownership, unchanged bytes and disuse before permanent removal.

- Queue asset commands and maintenance on the same receiver worker. Reject snapshots that would overwrite a live catalog and allow unmanaged UTF-8 names in migration inventories.

**Checked:** Focused cases cover restart, restored references, edited and unverified files, native decline, path conflicts, the exact expiry boundary, changed settings and backwards time. Joined builds and native-endpoint checks are pending Hub integration.

<!-- README -->
after: Supported receivers can move confirmed unused generated assets to Recovery
Restore verified assets with their references intact, and set how long each project keeps them in Recovery (round 1194).

<!-- docs/USABILITY.md -->
after: | Generated Live Link assets can outlast the scene objects that used them.
| A generated asset moved to Recovery is needed again. (round 1194) | Run `livelink assets restore <asset ID>` on a supported receiver. Recovery defaults to seven days per project. Restore needs verified ownership and an available original path. |

<!-- docs/ARCHITECTURE.md -->
after: | `assets::cleanup`, `assets::matches_sync`, `assets::removal_reason`
| `assets::restore`, `assets::expire` (`editor/artist126/assets/a126_assets_retention.cpp`) | Restore the original content path with renewed catalog references and apply the current project retention policy through a guarded native transaction. | Asset Recovery (ADR 0230). |
