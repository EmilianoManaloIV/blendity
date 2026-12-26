## 2026-12-26 (round 1193): Safe cleanup of generated assets

**Asked:** Move confirmed unused generated assets to Recovery after a complete matching sync.

**Changed (task 1193, ADR 0230)**
- Check the current project, destination, branch and sync epoch before probing assets.
- Require fresh proof of native identity, ownership, matching bytes and complete reference coverage before a guarded move. Keep the original path, engine ID and recovery timestamp in the catalog.

**Checked:** Focused cases cover incomplete and stale receipts, assets shared by two scenes, edited assets, unknown and external references, pending deletion, replay, native decline and Recovery path conflicts. Joined builds and native-endpoint checks are pending Hub integration.

<!-- README -->
after: Unity saves linked meshes under
Supported receivers can move confirmed unused generated assets to Recovery after a complete sync (round 1193).

<!-- docs/USABILITY.md -->
after: | A Unity asset pack (.unitypackage) couldn't be opened without Unity.
| Generated Live Link assets can outlast the scene objects that used them. (round 1193) | On supported receivers, a complete sync can move an unused asset to Recovery after the receiver verifies its identity, ownership, content and references. |

<!-- docs/ARCHITECTURE.md -->
after: | `net::Server`, `LineClient` (`core/net_server.cpp`); `livelink::Link`
| `assets::cleanup`, `assets::matches_sync`, `assets::removal_reason` (`editor/artist126/assets/a126_assets_cleanup.cpp`) | Gate Recovery moves on a current complete sync and fresh native evidence. The native transaction preserves metadata and publishes the staged catalog. | Asset retention and native receivers (ADR 0230). |
