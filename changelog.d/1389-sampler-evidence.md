## 2026-12-26 (round 1389): Record distinct Mansion sampler controls

**Asked:** Preserve the applied Path seed and the absence of a raster seed.

**Added (task 1389)**
- Frozen Mansion diagnostics show the algorithm, sample count and seed applicability for each renderer. Missing controls block validation. Archived v1 audits remain replayable.

**Checked:** CPU sampler regressions and offline replay. Native Look and visual approval remain separate.

<!-- tools/README.md -->
append:
- [Mansion sampler diagnostics](ll125/visual/frozen.md#reading-sampler-controls) distinguish the Path seed from explicit raster null.
