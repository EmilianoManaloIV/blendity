## 2026-12-26 (round 1417): Keep Unity built-in textures from blocking mesh recovery

**Asked:** Resolve the hidden default font texture rejection and show concurrent blockers.

**Fixed (task 1417)**
- Keep scanning past verified built-in 2D textures while retaining dirty project data, unknown objects and referenced meshes. Report multiple blockers in the disposable Unity probe.

**Checked:** Paired offline tests and storage checks passed. The package and probe compiled against both Unity reference sets. Native recovery awaits a fresh trial.
