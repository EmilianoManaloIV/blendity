## 2026-12-25 (round 1174): Keep Live Link UV channels and tangent splits

**Asked:** Preserve corner UVs, seam splits, normals, tangents and independent lightmap coordinates.

**Changed (task 1174, ADR 0055)**
- Validate baked lightmap coordinates in source triangle order. Compute MikkTSpace tangents with split handedness for the triangles written to GLB.

**Checked:** The isolated Windows mesh suite passed 297 checks, including GLB decoding and a clean snapshot comparison. Joined bridge checks are tracked by the hub.

<!-- README -->
after: Unity Live Link applies completed Blendity lightmaps
Live Link keeps surface and baked lightmap coordinates separate and writes split tangents for normal mapping.

<!-- docs/ARCHITECTURE.md -->
after: | `ColliderSender` and `collider_snapshot`
| `valid_baked_uv`, `triangle_tangents` (`editor/artist126/mesh/a126_mesh_channels.*`) | Source triangle lightmap validation and MikkTSpace frames for GLB triangle corners | Live Link mesh and bake export | task 1174 |
