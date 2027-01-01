## 2026-12-28 (round 1508): Keep the original Blockout when converting a mesh

**Asked:** Edit a mesh without losing the Blockout or creating another export identity.

**Added (task 1508)**
- Convert to Editable Mesh keeps the live Blockout hidden. Show either partner or inspect its properties without switching visibility.
- The pair resolves both display choices to the original export owner. Repeating conversion leaves existing mesh edits alone.
- Conversion copies the original collider so the editable mesh keeps its collision shape and can change its settings independently.

**Fixed after review**
- Model exports prefer the edited mesh when both partners are active, including exports that waited for a job.

**Checked:** Static wiring check only. The hub still needs to run the paired object, scene and editor tests and verify the export path.

<!-- README -->
after: Bend individual Blockout pieces along a path with the Curve modifier.
  Convert a Blockout to an editable mesh and switch back to the original to adjust its properties.

<!-- docs/USABILITY.md -->
after: | A Blockout had one material and no UVs
| An artist had to unbake a mesh to reach the original Blockout settings. (round 1508) | Convert to Editable Mesh keeps both objects. Open either partner's properties without changing the visible object. |

<!-- docs/ARCHITECTURE.md -->
after: | `Blockout`, `BlockoutPiece`, `BlockoutState`
| `blockout_pair::resolve`, `convert`, `show`, `export_owner` (`scene/blockout_pair.cpp`) | Reciprocal scene IDs connect the live source and a separate editable mesh. Use the visible member for geometry and the original object for placement identity. | Task 1508 |
