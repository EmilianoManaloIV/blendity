## 2026-12-20 (round 896): Live texture normals and axis materials

**Asked** Reduce redundant work in material shading and texture generation.

**Changed** Live normal samples blend only height for stacks with a single unmasked height generator such as Bricks. Generator passes check mapping once, and blended axis parts share projection weights.

**Checked** Added comparisons for live normals, four texture maps and axis shading with a Toon parent. Runtime checks, frame comparisons and timings await Hub verification.
