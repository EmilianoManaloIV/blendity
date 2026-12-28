## 2026-12-26 (round 1189): Preview linked asset folder moves

**Asked:** Group linked assets by type while preserving engine IDs and references.

**Changed (task 1189, ADR 0230)**
- Previews reserve occupied names case-insensitively and choose stable suffixes. Applying checks a fresh inventory and commits each move with its catalog update through the native adapter.
- A declined move or cancellation leaves the remaining files in their original locations. A new preview resumes the migration. Package scripts stay in place.

**Checked:** Focused C++17 syntax check. The repeatable fixture covers stable IDs and references, occupied names, stale previews, cancellation and resuming an interrupted transaction. Joined builds and native receiver acceptance are pending.

<!-- README -->
after: Unity saves linked meshes under `Assets/Blendity Live Link/Meshes/`.
Linked asset migration previews type folders and resolves occupied names before a native receiver moves assets (round 1189).

<!-- docs/USABILITY.md -->
after: | A painted or procedural texture never reached the engines
| Legacy linked files need new type folders without broken references or overwritten assets. | Preview moves, then apply with a receiver that can preserve native asset metadata and references (round 1189). |

<!-- docs/ARCHITECTURE.md -->
after: | `ColliderSender` and `collider_snapshot`
| `preview_layout`, `apply_layout` (`editor/artist126/assets/a126_assets_layout.*`) | Inventory-based type folders and guarded native migration with a staged catalog for each move | Native receiver transaction | task 1189, ADR 0230 |
