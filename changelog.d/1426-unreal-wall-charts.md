## 2026-12-26 (round 1426): Generate Unreal lightmap charts for untextured panels

**Asked:** Correct the initial saved wall copy refusal without skipping mesh validation.

**Changed (task 1426, ADR 0055)**
- In generate mode, an untextured mesh with constant UV0 can use padded lightmap charts for independent triangles or two-triangle faces. Existing material coordinates and supplied lightmap charts stay intact.
- Reject lost classic triangles, invalid render indices and unusable charts. Report the LOD and triangle and channel counts on build validation failure.

**Checked:** CPU geometry replay of both captured Wall66 revisions and existing static asset checks. Unreal build, live refresh and offline reload pending.
