# 1682 Distinguish submitted geometry from measured raster counts
- **Status:** in review
- **Authorization:** Owner asked for editor-wide mouse and display fidelity repairs.
## Evidence and acceptance
The Mouse1678 Arcade scene visibly renders on the 4070 SUPER yet reports 4772 triangles, 0 drawn, 0 culled and 0.00 ms render and shading in the overlay. Rasterizer::note_submitted only records submission counts. For frames with submissions but no measured raster pass, report submitted counts and mark unavailable timings, drawn and culling information as unavailable or omit them. Keep actual CPU measurements, screen size, frame and FPS displays. Do not infer hardware from zero or introduce synchronous queries. Cover Scene, Game and Profiler where they present these counters. No ABI change. Use shared formatting or availability helper in a new private editor header if needed. Test measured and submission-only examples with filter 1682.
## Ownership
| Role | Files |
| --- | --- |
| Implementer | src/editor/scene_view.cpp, src/editor/panels.cpp, src/editor/raster_display.inl, tests/test_hci.cpp, this task and changelog.d/1682-stats.md |
| Test engineer | tests/test_hci.cpp after implementer |
| Hub | build, desktop |
| Reviewer | Read only |
1680 is complete. Preserve other agents' edits. No PR.

## Implementation and evidence
Renderer3D::begin resets the counters in src/render/raster.cpp. Renderer3D::note_submitted in src/render/raster.h fills only the input counts. Renderer3D::flush records timing and output counts. The private raster_display.inl helper detects evidence of a measured pass from those fields without identifying a device. A frame with no timing or output evidence displays submissions alone. This includes a completely empty frame with no raster pass. Scene and Game retain measured editor and view times. Profiler uses the same availability check and skips graph segments with missing raster samples. The history in src/editor/editor.cpp stores only the elapsed raster time, so a zero sample leaves a gap.

Tests in tests/test_hci.cpp use the real submission method with 4772 triangles and a measured sample with and without full culling. The hub owns builds and desktop verification.

## Desktop evidence
Mouse1678/Arcade on the RTX 4070 SUPER showed 4772 triangles and seven objects submitted in both Scene and Game. The Game Stats panel retained CPU view time and dimensions. Profiler displayed Unavailable in the stage rows. The Windows checks passed 13/13 on Full and Lite, including measured zero counts. See local-build/verification/audit1650/*-1682-1682.log.
