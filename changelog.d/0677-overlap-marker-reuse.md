## 2026-12-04 (round 677): Reuse Scene overlap markers on a stable view

**Asked:** Reduce the cost of showing overlap markers on dense meshes while keeping their appearance and current results.

**Changed (task 0677, ADR 0163)**

- Reuse the composited marker pixels when the current marker inputs and underlying Scene pixels match. Draw normally when they change.

**Checked:** The framed 1,000-face fixture fell from 8.39–11.29 ms to 1.10–1.19 ms p95 across both run orders on two cores. The saved mesh, overlap counts and comparable Scene pixels matched. The focused and affected suites passed on Windows and Linux.

<!-- docs/PERFORMANCE.md -->
append:
## Round 677: warmed overlap markers on two cores

On the 1,000-face fixture, the warmed framed Scene p95 fell from 8.39–11.29 ms to 1.10–1.19 ms with two pinned cores, an 8 GiB ceiling and no swap. The editor compares the actual underlay before replaying the pixel patch, and keeps the normal draw as the fallback. See [task 0677](tasks/0677-overlap-marker-reuse.md) for the small and offscreen controls, cache lifetime and exact output comparison.
