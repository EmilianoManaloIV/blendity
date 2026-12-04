## 2026-12-04 (round 684): Reduce CPU Bloom sampling work

**Asked:** Speed up fresh CPU Game frames while preserving the display and camera output.

**Changed (task 0684)**

- Reuse the eight overlapping bilinear samples between neighboring output pixels in each CPU Bloom downsample row. Each output still combines the same samples in the original order.

**Checked:** With two pinned cores, an 8 GiB ceiling and zero swap, the forced Low-tier World Game median fell from about 78 ms to 71 ms in both run orders. HDR, color, depth and picking buffers matched exactly. Both native Windows variants and the affected Linux groups passed on the isolated candidate.

<!-- docs/PERFORMANCE.md -->
append:
## Round 684: CPU Bloom on fresh Game frames

The Low-tier World fixture at 524 × 257 fell from 77.66–77.69 ms to 70.54–70.84 ms median Game work. At 782 × 383, World fell from 121.72–123.37 ms to 114.80–115.17 ms and the small scene fell from 51.43–52.15 ms to 45.81–45.95 ms. These are forced Game redraws on two cores. The held Game medians changed by at most 0.012 ms. See [task 0684](tasks/0684-cpu-game-frame-attribution.md) for the paired controls and exact pixel, depth, ID and HDR evidence.
