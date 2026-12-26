## 2026-12-25 (round 1322): Keep Live Link mesh triangles aligned with lightmaps

**Asked:** Fix linked meshes rejected when the sender delivered the same geometry through different routes.

**Fixed (task 1322, ADR 0183 and 0213)**
- Ordinary and reusable Live Link meshes now choose diagonals in source space before reversing winding for GLB. This keeps triangle corners aligned with supplemental meshes and baked lighting while preserving UV seams.

**Checked:** All 37 focused CPU checks passed. Both meshes matched all 228 baked triangles across seven offline captures. Joined tests, stress and live editor checks remain with the Hub.

<!-- README -->
after: Unity Live Link applies completed Blendity lightmaps
  Live Link preserves the baked triangle diagonals when sending linked meshes and reusable geometry (round 1322).

<!-- docs/USABILITY.md -->
after: | Live Link took four manual steps
| Live Link could reject baked lighting on an unchanged mesh because its diagonals changed during export. (round 1322) | Ordinary and reusable meshes follow the same source triangles as the bake. |
