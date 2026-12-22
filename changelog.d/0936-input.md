## 2026-12-21 (round 936): Check mesh interiors before fitting Auto Colliders

**Asked** Separate closed shells and cavities from sheets and intersecting surfaces.

**Changed** Mesh analysis preserves evaluated face indices and reports boundary loops, handles, nesting depth and thin surfaces. Fitting can refuse uncertain interiors even when bounding boxes alone cannot distinguish contact from separation.

**Verification** Task 0936 tracks isolated checks and the remaining integrated runs.

<!-- docs/ARCHITECTURE.md -->
after: | `meshops::subdivide_catmull_clark`
| `ac123::analyze_input` (`scene/ac123/input.*`) | Evaluated mesh shells, boundary loops, nesting and contact checks for Auto Colliders | Corner topology and face triangulation | task 0936 |
