## 2026-12-12 (round 715): Reuse CPU Bloom tent coordinates

**Asked:** Reduce CPU Bloom redraw time in the Game view and when Scene and Game share the window.

**Changed (task 0715)**

- Prepare the clamped sample addresses and weights once per axis at each eligible pyramid level using a table below 64 KiB. Use the original sampler for levels that exceed the bound or if allocation fails.

**Checked:** Six GCC runs matched the direct outputs and the real Game and split captures matched all 68 raw checkpoints. Both MSVC Release configurations matched the production RGB planes and packed output within flavor, including forced allocation failure. The original dependency-free fixture-local one-ULP difference is recorded in the task. The combined GCC build passed 55,112 lighting, render and editor checks and completed 26 quick editor-render and 39 responsiveness rows.

Combined Windows Release passed 55,095 dependency-free and 55,118 optional-library CPU checks per arm, with matching quick rows and raster and CPU path-traced F12 coverage.

<!-- docs/PERFORMANCE.md -->
append:
## Round 715 CPU Bloom tent coordinates

In mirrored two-core, 8 GiB CPU runs, median redraw frame-body times fell by 8.24 and 7.93 ms in Game-only and 11.08 and 11.97 ms in split Scene and Game, beyond matched stock drift in both orders. Candidate medians were about 68 ms and 88–89 ms, respectively. Filters-off frame-body changes stayed within stock drift. The default split held frame was 0.104 ms slower in reverse against 0.093 ms of stock drift.
