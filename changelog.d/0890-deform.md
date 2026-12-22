## 2026-12-20 (round 890): Reuse temporary storage when computing Mesh Deform weights

**Asked:** Reduce the cost of first applying Mesh Deform while keeping later cage edits accurate.

**Changed (task 0890)**
- Reused temporary arrays across rows of weights and sine values within each triangle.
- Added a comparison of 20,002 deformed vertices after cage and mesh edits against a fresh binding.

**Checked:** Reviewed cache invalidation and scratch lifetime. Both Windows configurations passed 16 checks. Linux and performance verification remain open.
