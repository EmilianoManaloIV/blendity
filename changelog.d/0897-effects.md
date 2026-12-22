## 2026-12-20 (round 897): Line Art depth and crease checks

**Asked:** Reduce Line Art processing while keeping the same edge detail.

**Changed (task 0897):** Line Art stops looking for a straighter tangent once it finds zero bend. It skips the reciprocal depth calculation where linear depth already rules out a silhouette.

**Checked:** All 33 focused full Windows filter checks passed. Joined benchmarks remain open.
