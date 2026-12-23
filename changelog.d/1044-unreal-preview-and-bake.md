## 2026-12-22 (round 1044): Preview and bake Unreal volume groups

**Asked:** Preview Live Link volumes in Unreal and update persistent level actors without disturbing Blueprint references.

**Added (task 1044, ADR 0203)**
- Editor-only previews resolve analytic shapes and AC2 trigger references. The explicit bake updates level actors by group ID and keeps local bindings.
- A retirement clears the preview. The bake action can also clear generated geometry on the persistent actor while keeping its references.

**Checked:** Added editor automation for stable identity, rename, retirement and disconnect. Unreal execution and save/reopen verification require the hub's joined engine run.

<!-- README -->
after: Unreal Live Link accepts static Auto Collider sets
Unreal Live Link previews volume groups and bakes them to persistent level actors (round 1044).

<!-- docs/ARCHITECTURE.md -->
after: | `ColliderSender` and `collider_snapshot`
| `FBlendityLinkApplier::BakeVolumes()` | `bridges/unreal/BlendityLiveLink/Source/BlendityLiveLink/Private/BlendityLinkVolumes.cpp` | Bake resolved Live Link geometry to a persistent Unreal volume actor keyed by group ID (task 1044). |
