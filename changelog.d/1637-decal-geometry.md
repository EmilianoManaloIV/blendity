## 2026-12-30 (round 1637): Fit a decal to visible surfaces

**Asked:** Wrap an image across curved meshes and adjacent walls while preserving target UVs.

**Changed (task 1637, ADR 0251):** Clip the viewport triangles against the projector bounds, carry their host UVs and material slots, and split partially occluded faces. Planar, conforming, cylindrical and spherical modes share the same output geometry. Curved wraps split around the rear seam.

**Checked:** GCC syntax checks passed for the projection and unit tests. The hub owns combined builds and execution.

<!-- README -->
after: Bend individual Blockout pieces along a path with the Curve modifier.
Project decals onto flat, uneven, cylindrical and spherical surfaces (round 1637).

<!-- docs/ARCHITECTURE.md -->
after: | `scene/mesh.*` | `positions`
| `decal::project` | `src/scene/decal_projection.cpp` | Clip visible triangles and retain host UVs for decal baking. |
