# 0919: Refresh live paint mip levels

- **Status:** in review
- **Authorization:** 1.2.2 task 0892, investigate stale previews and oversized uploads
- **Requirements:** R-04, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **PR:** #549

## Goal

A quick survey on 9ff21732 confirmed paint coverage on the first press but no colour change in the rendered patch until release. A scratch experiment forcing level zero restored feedback in all 81 pixels. Preserve normal texture filtering and final paint output while fixing stale lower mip levels.

## Scope and verification

Update just the affected mip rows with the same box filter as texture creation. Transfer those rows to GPU views without uploading a whole texture for each dab. Check scene invalidation and asynchronous replacements during the stroke. Preserve original fallback paths, Undo, cancellation and committed cache behavior. Compare dirty updates against freshly built chains including odd sizes and narrow textures. Exercise device readback, native paint tests and quick and full survey strokes through 0918. Check immediate and warmed frames separately, including a negative control. Report limitations and obtain independent review before publishing.

## Additional regression during the held-stroke test

The second press within the double-click interval triggered Frame Selected in Paint Mode. The camera moved from 1.800 to 1.905, the object's ID under the brush changed from 4 to 0 and the drag lost all subsequent dabs. Exclude Paint Mode from the Scene view double-click framing gesture, like Sculpt. Verify a second press leaves the camera fixed, the full texture replaces the placeholder while held, and identical drags from warm and cold starts affect the same number of mip texels. Keep ordinary object framing unchanged.

## Outcome

The dirty row range now covers actual colour writes. Multiple dabs from the same pointer move share a flush. The CPU applies the same linear-space filter as a full texture build to the affected rows of each level. The GPU copies those regions in one submission. Scene and Game views across windows discard cached frames after changes. If a surface starts as a placeholder, the editor keeps dirty rows and restores the live colour writes on the full-sized texture after it arrives.

An early version detached the live paint images on an overlapping write. The stencil test retained the original image and read zero texels even through the white half on Windows and Linux. The final version keeps the live buffers stable and takes a private snapshot for the worker, using the same recursive copy as final rendering. The full Windows stencil case now reads zero texels through black and 59,987 through white. No original assertion changed.

The snapshot copies 13 bytes per pixel per loaded paint layer at dispatch, about 13 MiB for 1024 square and 208 MiB for 4096 square, plus allocation overhead. This includes nested layers. The existing job planes estimate does not include this additional copy. Large multilayer peak memory and dispatch latency need separate measurement. No claim of improved throughput follows from this fix.

Independent review covered the row arithmetic, device transfer and worker lifetime. With BLENDITY_TEST_FILTER=0919 the editor test passed 23 checks. A press produced 66 red texels at mip 2. Dragging reached 194 on both a ready texture and a 16-pixel placeholder replaced during the stroke. The test includes cancellation, release, Undo and a controlled double-click. Render passed 522 checks comparing refreshed mip levels against rebuilt chains, including odd sizes and 1-pixel dimensions. GPU passed 58 checks on the full Windows build with actual readback. Builds without Vulkan cannot verify the device path.

The editor group passed 5,683 checks on full Windows, 5,655 on reduced Windows and 5,673 on reduced Linux. The final Windows GPU and render groups passed 2,820 and 41,443 checks. Linux ASan and UBSan passed the focused editor and render checks and the stencil regression. The [survey](../perf/0910-results.md#live-paint-feedback) still exceeds the 16.7 ms continuous budget.
