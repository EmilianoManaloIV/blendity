## 2026-12-31 (round 1667): Shading on wrapped decals

**Fixed (task 1667)** Wrapped decals and fallback previews retain the surface normals across every projected patch. The decal follows smooth curves and keeps sharp edges under nonuniform and mirrored scaling.

**Checked** Added a regression comparing rendered positions, UVs and normals on two spherical bands through wrapping, freezing and fallback approval. Full and Lite each passed 5,479 checks. All 360 transferred normals matched the source within 0.00000007. Checked the dome in the Full candidate by mouse.

<!-- README -->
append:
Wrapped decals follow the surface shading across smooth curves and sharp edges.

<!-- docs/USABILITY.md -->
append:
| Shading steps across a decal on a smooth dome | Fixed | Carry the surface normals into the wrapped mesh and fallback preview. |
