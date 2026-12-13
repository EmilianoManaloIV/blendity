## 2026-12-04 (round 692): Share the editor mesh raycast

**Asked:** Reuse the editor's nearest surface search for camera focus, light aim, sketch depth, and surface snapping.

**Changed (task 0692)**

- Route the editor callers through one posed-mesh traversal while preserving each route's exclusions. Reuse the hit object's inverse transform when finding the snap normal.

**Checked:** Exact Linux and Windows #528 fixtures preserve hit points, normals, camera focus and aim, surface drop, saved placement and Undo. On the combined #530 Linux build, matched editor, modeling, animation and VR suites passed in both arms. Paired editor fuzz passed 1,500 frames per Linux arm with no crashes, stale pictures or missed changes. Both joined Windows configurations passed their named suites, exact R5 and paired editor fuzz. Dependency-free modeling assertion totals differed by two with identical ordered pass cases. No latency claim.
