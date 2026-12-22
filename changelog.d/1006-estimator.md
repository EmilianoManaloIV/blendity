## 2026-12-22 (round 1006): Tune compound selection for connected geometry

**Asked** Improve Auto Fit and compare with hand tuning in complex scenes.

**Changed (task 1006, ADR 0196 and 0204)**
- Prefer exact compounds from eight triangles per child. Keep sampled fits on static meshes.
- Scan physics bindings once per object and run single-body worlds without worker dispatch.

**Checks** Exercise exact L stairs, switching to Mesh and restoring the original treads. Compare simulation and ray queries separately in Unity.
