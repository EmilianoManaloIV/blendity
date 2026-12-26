## 2026-12-26 (round 1368): Center CPU Path rays for diagnostic captures

**Asked:** Align the primary sample with a raster pixel center and identify the random stream used for shading.

**Added (task 1368, ADR 0216)**
- Headless reference jobs can request `BLENDITY_REFERENCE_SAMPLING=center-v1` with a valid reference ID. The completed one-sample CPU Path receipt records the center algorithm and PCG seed. Incompatible settings produce no reference receipt. Ordinary rendering keeps its existing offsets and random sequence.

**Checked:** Focused CPU ray and random-state comparisons against 214db0f36. Joined render and editor suites and paired URP captures remain with the Hub.
