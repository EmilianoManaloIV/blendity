## 2026-12-03 (round 672): Reuse the stationary CPU viewport shadow map during motion

**Asked:** Reduce repeated shadow work on two-core systems during dense playback.

**Changed (task 0672, ADR 0026)**

- Keep the CPU viewport's stationary shadow layer reusable within the same fitted center and radius buckets when the inputs match. Continue drawing moving casters at the current pose. Use the exact fit when the stable frame cannot safely cover the scene.

**Checked:** In paired 30-frame dense traces, stationary rebuilds fell from 30 to zero in both orders. Editor work p95 fell from 148.09 to 115.46 ms and from 144.60 to 123.76 ms. Bucket crossings still rebuild as needed. In the separate crossing trace, simultaneous center and radius changes averaged 2.73 ms more editor work. Focused comparisons exercised exact composed depth, recentered coordinates, receiver coverage, and tight final-render bounds. Both combined Windows variants and Linux passed the affected suites. The paired Linux editor stress runs reported no crashes, stale pictures, or missed changes.

<!-- README -->
after: Selecting Low releases oversized shadow planes in CPU viewports (round 631).
  CPU viewport shadows reuse stationary depth while a moving caster stays within the same fitted bucket (round 672).

<!-- docs/PERFORMANCE.md -->
append:
## Round 672: stationary CPU viewport shadow reuse

In the generated dense playback fixture on two pinned WSL cores, 8 GiB and zero swap, the stable shadow frame eliminated 30 stationary redraws per trial. The map still drew the moving caster at each pose. The separate crossing probe measured a mean 19.37 ms reduction within a bucket, a mean 2.81 ms reduction at center-only changes, and a mean 2.73 ms increase at combined center and radius changes. Dense frames still exceeded the 6.944 ms work budget. See [task 0672](tasks/0672-stable-cpu-shadow-frame.md) for the timing, coverage, and isolated controls.
