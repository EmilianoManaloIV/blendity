## 2026-12-27 (round 1444): Preserve the Unity paired room baseline

**Asked:** Prevent a second save from changing the lighting bytes under verification.

**Fixed (task 1444)**
- Keep the first-session scene files through reload, reject unexpected dirty scenes and retain exact file hashes.

**Checked:** Offline paired room controls and Unity reference compilation. Fresh editor trials await the joined pin. Geometry stress does not apply.
