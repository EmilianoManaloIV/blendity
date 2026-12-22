## 2026-12-20 (round 859): Render, Lighting and Profiler status

**Asked:** Identify the camera, output and progress, and protect current lighting when replacing a bake.

**Changed (task 0859)**
- Render shows the next camera and dimensions, identifies the last completed render and marks partial images. Preview progress follows the running job. Save becomes available once an image arrives.
- Lighting shows the destination and current data. Restarting after cancellation drops any pending results from the old bake. Profiler separates CPU and GPU lightmap texels for the last completed bake.

**Checked:** Four focused editor cases cover camera and output identity, progress, late cancellation and device counts. Execution status in task 0859.

<!-- README -->
after:   On two-core systems, heavy automatic overlap checks after large edits wait briefly for the geometry to settle (round 669).
  [Check render and bake status](docs/tasks/0859-render-status.md#reading-results) and compare CPU and GPU bake work.

<!-- docs/USABILITY.md -->
after: | Four colour signals for two tab states
| A changed camera could be mistaken for the source of an earlier image. | Render separates the next camera from the last completed render and identifies partial images (task 0859). |
