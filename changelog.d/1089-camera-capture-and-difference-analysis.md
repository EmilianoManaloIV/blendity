## 2026-12-22 (round 1089): Fixed camera comparisons

**Asked:** Locate rendering differences across matched Live Link camera views.

**Added (task 1089, ADR 0216)**
- Capture a completed Blendity raster crop and compare matching receiver pixels on a worker. Masks isolate silhouette, depth, linear luminance or display color errors. RGB-only comparisons leave geometry unavailable.

**Checked:** Synthetic fixtures cover matching images, camera movement, missing light, normal reversal and material changes. Native and joined receiver runs await Hub verification.

<!-- docs/ARCHITECTURE.md -->
after: | `tests_round382`
| `capture_reference`, `compare_frames` (`editor/ll125/ll125_compare.cpp`) | Freeze raster crops and measure matched pixel differences on demand | - | task 1089, ADR 0216 |
