## 2026-12-25 (round 1337): Unity scene-linear diagnostics

**Asked:** Collect native HDR and render settings for visual verification.

**Changed (task 1337, ADR 0216)**
- Unity editor probes can request separate display and scene-linear frames from a Linear URP camera with post processing off. Each pass reports its camera, frame and controls. Missing pass data blocks export.

**Checked:** CPU mock passed 20 refusals, recovery, orientation and hashes. Package compilation and PNG writer checks passed against Unity 2022.3 and 6000.6. Native calibration and joined checks remain with Hub. Geometry stress does not apply.

<!-- README -->
after: In Unity use the Camera component menu
For diagnostics call `RenderProfiles.CaptureLinear(camera, absolutePngPath, width, height)` in a fresh scratch folder with Unity 6 URP. Use a single HDR game camera, Linear project, native scale, no MSAA, active renderer features or post processing. The adjacent `.linear.rgb` holds top-left RGB float32 little-endian pixels. Check the hashes and both passes in `.linear.json`. Unity time alone cannot verify playback alignment.
