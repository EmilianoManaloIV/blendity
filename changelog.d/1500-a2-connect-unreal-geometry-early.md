## 2026-12-28 (round 1500): Unreal shared mesh previews follow edits

**Asked:** Keep shared placements current while leaving disconnected packages independent.

**Changed (task 1500)**
- Unreal updates transient placements that share the previous live mesh. A local override keeps its own copy. Paired placements can follow a canonical source, freeze or unlink. Explicit scene baking keeps its existing save and disconnect path.
- Delayed follower previews keep the latest shared geometry visible. When the canonical placement freezes, native copies sharing its exact body can follow the promoted source.

- A paired connection accepts the initial managed mesh for each announced placement, including frozen and unlinked copies. An invalid source cannot detach an existing placement.

**Checked:** Eight scene bake source checks passed. Added SharedPreview automation and paired offer coverage. Native execution and the disconnected package reopen await a Hub slot. No modeling stress applies to bridge routing.

<!-- README -->
after: Unreal Live Link accepts static Auto Collider sets
Unreal Live Link updates shared transient mesh previews while leaving baked packages independent (round 1500).

<!-- docs/USABILITY.md -->
after: | A .blend or an Unreal level
| A shared Unreal preview could keep an older mesh after an edit. | Transient copies follow the live mesh while local overrides and disconnected assets keep their geometry (round 1500). |

<!-- docs/ARCHITECTURE.md -->
after: | `bridges/unreal/.../BlendityLinkProtocol.cpp`
| `FBlendityLinkApplier::FlushSharedPreviews`, `FBlendityProjectSync::Deliver` (Unreal bridge) | Rebind shared transient placements after accepted geometry updates, with paired freeze and unlink handling | task 1500 |
