## 2026-12-31 (round 1649): Shared UV contact and projection performance

**Asked** Test decal workflows under production load and repair failures.

**Checked (task 1649, ADR 0251 and 0252)** src/image/decal_bake.cpp now distinguishes rounding at shared UV vertices from genuine overlap. src/scene/decal_projection.cpp skips triangles entirely outside planar projectors before allocating clip polygons. The organic mean update fell from 1657 to 476 ms in paired local stress runs. All 13 workloads had zero problems.

<!-- README -->
append:
UV decals tolerate tiny rounding differences on shared corners. Planar projectors skip distant triangles.

<!-- docs/USABILITY.md -->
append:
Curved mesh decal baking accepts shared corners separated only by floating point rounding.
