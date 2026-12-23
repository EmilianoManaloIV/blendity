## 2026-12-22 (round 1073): Reuse static assets within a Live Link session

**Asked:** Share repeated props while keeping their placement, material assignments and triggers independent.

**Added (task 1073, ADRs 0178 and 0183)**
- Added a sender cache for geometry, textures, lighting pages and materials. It stages changes per peer, emits only new payloads and retires generated session handles after the final reference.
- Placement changes can reuse the existing assignments. Cancelling a staged transfer preserves the previous binding.

**Checked:** CPU fixtures added for sharing, edits and recovery. Joined native and receiver checks remain with the Hub.

<!-- docs/ARCHITECTURE.md -->
after: | `tests_round382`
| `assets::PeerAssets` (`editor/ll125/ll125_assets.cpp`) | Per-session static resource sharing. Stage one assignment, commit after delivery or cancel to retain the previous references. | Generated session handles only | task 1073 |
