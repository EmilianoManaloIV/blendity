## 2026-12-31 (round 1669): Keep the image visible during a projection change

**Fixed** When the Inspector moves a wrapped decal's projector, the previous patch keeps its world position and shading until the new projection is ready. This includes approved UV fallbacks.

**Checked** Added mouse checks for both directions on moving and frozen decals, including the pending preview, its UVs, normals, winding and the original mesh. Added a zero-scale projector case and a tiled dome that requires fresh fallback approval.

<!-- README -->
append:
Wrapped decals stay visible while the Inspector updates their projection.

<!-- docs/USABILITY.md -->
append:
| A decal briefly vanished while switching to or from radial projection | Fixed | Keep the previous wrap in place until the new projection is ready. |
