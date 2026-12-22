## 2026-12-20 (round 899): Preview lighting and planar reflections

**Asked:** Measure lighting refinement and repeated reflections while preserving brightness, occlusion and color.

**Changed (task 0899)**
- A single mirror counts matching pixels directly. Full-size captures flip columns without dividing each pixel coordinate. The gather timing log identifies the backend that processed each card's samples.
- The lighting checks compare repeated mixed reflections, cap the fixture's target storage and report preview stages, CPU tracing and directional bounce separately.

**Checked:** All 96 focused Windows lighting checks passed. Joined benchmarks remain open.
