## 2026-12-31 (round 1639): Editable decals and saved-scene transfer

**Asked** Place an image over an evaluated surface, preserve the original textures and transfer only saved changes.

**Added** Decal and original surface components, wrapped transparent geometry and ordered UV composites. Data-only decals use UV projection to preserve host color. Large interactive texture jobs use an asynchronous preview. A scene save resolves pending output before Live Link reads it. Empty projector helpers stay local.

**Fixed** Front-facing images read left to right. A surface shared between renderers regains the original reference after deletion. Later material assignment, roughness edits and position edits on generated UVs survive removal.

**Checked** The Windows Full and Lite decal suites exercised all eight projection and output combinations. Saved placement, motion and removal reached all four native receivers. See tasks 1639 and 1640 for coverage boundaries.

<!-- README -->
append:
Place a Decal from Create or Textures and choose a transparent wrapped mesh or an editable UV layer.

<!-- docs/ARCHITECTURE.md -->
append:
| Surface decals | src/scene/decal_state.h and src/editor/decal_editor.cpp | Project edited surfaces, retain originals and publish ordinary mesh and material outputs on save. |

<!-- docs/USABILITY.md -->
append:
| Decal placement | Fixed | Choose an image in Create, click a surface and change projection or output in the Inspector. |
