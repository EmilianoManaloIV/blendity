## 2026-12-21 (round 915): Viewport shadow depth bias

**Asked** Investigate differences between CPU and GPU lighting on a normal-mapped sphere.

**Changed (task 0915)** GPU viewport shadow maps now use the same resolution-dependent depth bias as CPU maps.

**Checked** Both resolutions passed. With 0916 the normal map agrees within three levels on 99.98% of the measured pixels, up from 97.31%.
