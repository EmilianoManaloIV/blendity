## 2026-12-26 (round 1276): Preserve local Blender material slots on reopen

**Asked:** Keep saved Blender material assignments when Live Link replays a mesh without sender slots.

**Fixed (task 1276, ADR 0055)**
- The bridge ignores protected LOD updates and checks face slots against the declared list before applying meshes. A replay without that list
  can preserve a shared mesh with locally edited assignments after reopening.
- A whole object update without materials clears the previous sender list.

**Checked:** 28 Blender bridge and 4 legacy mesh-asset Python tests passed. The Hub's Blender 5.2.2 write and reopen checks passed for sparse and fully assigned slots.

<!-- README -->
after: Unity saves linked meshes under
Blender preserves local slots on shared meshes after reopen.

<!-- docs/USABILITY.md -->
after: | Live Link took four manual steps each session
| A local material slot could cause Blender to reject a legacy mesh replay after reopen. (round 1276) | Blender validates sender slot lists and preserves local assignments on a shared mesh. |
