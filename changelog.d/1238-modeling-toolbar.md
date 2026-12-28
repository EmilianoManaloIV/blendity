## 2026-12-26 (round 1238): Modeling tools follow the selection

**Added:** Modeling Tools shows a compact set of actions for objects, vertices, edges, faces and selected N-gons. Right-click a command to keep it in the workspace's Quick Favorites. Pinned commands stay visible with an explanation when unavailable. Search Commands opens the command palette.

**Checked:** Added a pentagon fixture for triangulation and disabled activation plus stale selection checks. Joined editor and matrix checks are pending.

<!-- README -->
after: In **N-gon Mode**, click a flat face
  **Modeling Tools** suggests actions for the current selection. Add a command to **Quick Favorites** to keep it visible when the selection changes.

<!-- docs/USABILITY.md -->
after: | The modeling tools were only in the Inspector of a selected object.
| The next modeling action was buried in the full list of tools. (round 1238) | The Modeling Tools toolbar follows the selection and keeps that workspace's Quick Favorites in reach. |

<!-- docs/ARCHITECTURE.md -->
after: | `push_pull` wrapper (free-standing faces)
| `Editor::draw_modeling_toolbar` (`editor/artist126/modeling/a126_modeling_toolbar.cpp`) | Offers tools for the active selection and resolves Quick Favorites by name after the frame. | ADR 0060, ADR 0145 |
