## 2026-12-19 (round 838): Quick and Compact UV packing

**Asked:** Improve UV performance and offer more efficient packing choices.

**Changed (task 0838, ADR 0185)**
- Quick Pack leaves islands upright. Compact Pack compares nine row widths to use more of the tile.
  Change Method in Adjust Last to compare them from the same UVs.
- Pack reuses convex hull storage across islands and avoids two extra passes over tall islands.

**Checked:** 98 focused Windows checks and a CPU benchmark of fragmented and curved islands. See task 0838.

<!-- README -->
after: Textures cards follow paint Undo and Redo (round 639).
  [Quick and Compact UV packing](docs/guides/uv-packing.md) preserve orientation or try several row widths.

<!-- docs/PERFORMANCE.md -->
after: ## UV projection and island costs (round 644)
[UV packing methods](tasks/0838-uv-packing.md#outcome) compares CPU times and tile coverage on two synthetic meshes.
