## 2026-12-26 (round 1210): Stage Blender mesh replacements before swapping

**Asked:** Keep Blender's collections and mesh data usable during exact Live Link updates and reconnects.

**Changed (task 1210, ADR 0055)**
- Validate geometry and deforms before writing them. Build replacement meshes and material slots in a temporary datablock. Stage shape keys and the armature before replacing an existing rig. Keep the receiver object's collection and existing references when publishing the complete mesh.
- Retire only unused mesh data tied to the receiving object by bridge metadata. Preserve shared data and local assignments. Reject revision envelopes until the corresponding contract is negotiated and implemented.

**Checked:** Eight NumPy wire tests and four existing mesh-asset tests passed. The Blender Undo and reopen fixture and joined sender acceptance are pending Hub execution.

<!-- README -->
after: Unity saves linked meshes under
Blender stages exact mesh and UV updates and preserves shared mesh data.

<!-- docs/USABILITY.md -->
after: | Live Link took four manual steps each session
| A failed Blender mesh update could leave an unused temporary mesh. (round 1210) | The bridge discards a failed staged mesh and keeps the last complete mesh. |

<!-- docs/ARCHITECTURE.md -->
after: | `VersionControlState`
| `Applier.on_mesh` and `mesh_assets` | `bridges/blender/blendity_livelink/` | Validated native mesh replacement, corner attributes and guarded datablock retirement (task 1210) |
