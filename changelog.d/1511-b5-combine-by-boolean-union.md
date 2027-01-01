## 2026-12-28 (round 1511): Combine Blockout solids by Boolean union

**Asked:** Merge intersecting Blockouts and keep hidden originals.

**Added (task 1511)**
- A scene operation uses the existing Manifold solver on evaluated meshes. Each input keeps its own material slots. The new mesh uses the first Blockout's origin.
- The operation refuses invalid solids, external mesh sources that could reappear, stale builds and edits during the solve. Only a successful application hides the original roots. Builds without Manifold report the missing solver.

**Checked:** Focused tests written for intersecting boxes, a mirrored transform, a through opening, materials, invalid inputs and rollback. Joined native runs and Blockout stress pending the hub's slot.

<!-- README -->
after: Bend individual Blockout pieces along a path with the Curve modifier.
Combine Blockout solids by Boolean union with Manifold and keep the originals as hidden backups.

<!-- docs/USABILITY.md -->
after: | A cutting box could not be drawn on a face of a Blockout
| Artists needed a single solid without losing the original Blockouts. (round 1511) | Boolean union makes a mesh and leaves the original roots inactive in their hierarchy. |

<!-- docs/ARCHITECTURE.md -->
after: | Snap and join |
| Boolean union | `scene/blockout_union.cpp`, `blockout_union_prepare`, `blockout_union_build`, `blockout_union_apply` | Capture evaluated solids, solve on the worker, recheck inputs before creating the mesh and hiding the original roots (round 1511). |
