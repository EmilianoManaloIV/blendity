# 1706 decal-uv
- **Status:** in review
- **Authorization:** Owner requested fixes to release failures.
- **Requirements:** Existing feature behavior
- **Decisions:** No architectural changes
- **PR:** #557
- **Implementation:** Implementer with native verification by the Hub
## Goal
Restore 1638 tiled wall unique UV and remap on dependency free builds. Keep source unchanged, valid chart bounds, original sampled appearance and reject invalid maps.
## Scope
|Owner|Files|
|---|---|
|Implementer|src/image/decal_bake.cpp and tests/test_decal_material.cpp, this spec and changelog.d/1706-decal-uv.md|
|Hub|Native builds and combined verification|
## Acceptance
Fix the corresponding CI failures from job 164361935031 (C:/bdwork/164361935031.log). Do not weaken tests. Pin product fixes with regression coverage. Explain any stale test changes with evidence. Confirm affected groups locally and on hosted builds.

## Verification
Run the unchanged 1638 tiled-wall test and the new 1706 regression in `decal_material`. Check the optimized dependency-free build alongside the regular editor tests. Inspect shared diagonal contact, real overlap, storage bounds and invalid map rejection.

## Outcome
The original Linux CI run failed at `tests/test_decal_material.cpp:85` before remapping. The same group passed all 51 checks in isolation on Linux with optimization disabled and Windows Lite before this patch. The two runs are recorded in `audit1650/before1706.log` and `before1706win.log`.

The CI binary reproduced the failure on WSL. The debugger recorded an overlap report for the square in `audit1650/gdb1706.log`. Both triangles have identical shared UV endpoints at 0.0197999999 and 0.980200052 on each axis. For those binary32 inputs the exact square of the diagonal component exceeds its rounded double product by 5.55e-17. The Linux CI artifact's `bl::decal::separated` contains `vfmsub132sd` at 0x1087ae9 and 0x1087b1e. A fused multiply-subtract can therefore report a positive area for the third point at the edge endpoint. Compiling the original `decal_bake.cpp` with `-O2 -mfma` reproduced all four failed assertions in `audit1650/beforefma.log`. The separating-axis test now recognizes exact contact directly. The regression includes the recorded chart and the original tiled-wall test remains intact. The combined Room and decal checks passed on Windows Full (688) and Linux (709), including optimized Linux UV arithmetic.

Independent review approved the combined changes. See C:/bdwork/win1707.log and C:/bdwork/audit1650/test1707.log. Hosted CI remains pending.
