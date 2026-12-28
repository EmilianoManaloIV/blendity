## 2026-12-25 (round 1196): Resolve Live Link lighting policies

**Asked:** Set a project lighting policy with per-object overrides.

**Changed (task 1196, ADRs 0183 and 0114)**
- Resolve Hybrid, Blendity and Engine against destination support, package availability and receiver-local lighting.

**Checked:** The focused policy cases cover inheritance, reset, missing support and protected local lighting. Joined editor and receiver verification remains with the hub.

<!-- docs/ARCHITECTURE.md -->
after: | `lightmap_layout`, `LightmapUvCache`
| resolve() (editor/artist126/lighting/a126_lighting_policy.cpp) | Resolve Hybrid, Blendity and Engine against destination support, package availability and receiver-local lighting. | Task 1196 |
