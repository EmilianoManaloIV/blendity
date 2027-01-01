## 2026-12-31 (round 1638): Project decals into editable textures

**Asked:** Keep a decal from repeating on tiled walls and preserve material detail when baking.

**Added (task 1638, ADR 0251):** Check missing, collapsed, overlapping and tiled UVs. Generate unique UVs on a copy and remap the original textures by material slot. Composite color in linear space, preserve opacity, combine height with normals and extend texture borders. A standalone decal stores its coverage in straight alpha.

**Checked:** MSVC syntax checks passed for the implementation and six test cases. The hub owns runtime verification.

<!-- docs/ARCHITECTURE.md -->
after: | `bake_textures`, `write_baked_textures`, `baked_material`
| `decal::uv_issue`, `unique_uv`, `remap`, `bake` in `src/image/decal_bake.h` | Check UV islands, transfer source maps and composite a projected layer or produce a transparent overlay (round 1638). | Surface decals |
