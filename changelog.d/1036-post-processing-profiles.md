## 2026-12-23 (round 1036): Temporary camera profiles

**Asked:** Preview room lighting effects without changing saved cameras.

**Added (task 1036)**
- Blend exposure, RGB tint, contrast, saturation, bloom and vignette independently for each camera. Report unsupported bindings and native range limits.

**Checked:** Focused coverage in vg124_1036. Joined editor and graphics verification pending.

<!-- README -->
after: The console reports unavailable camera view transforms
  Volume profiles can layer temporary grading, bloom and vignette over camera filters (round 1036).

<!-- docs/ARCHITECTURE.md -->
after: | `edit::adjustment_infos`
| `sample_postfx`, `postfx_stack` | `scene/vg124/postfx.cpp`, `render/vg124/postfx.cpp` | Per-camera volume blending and temporary native filter passes (round 1036) |
