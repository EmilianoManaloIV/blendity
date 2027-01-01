## 2026-12-31 (round 1682): Show submitted geometry when raster counts are unavailable

**Fixed** Scene and Game now show how many triangles and objects were submitted when a frame lacks measured draw and culling counts. Profiler marks missing stage times as unavailable and leaves gaps in its raster timing graph. Measured frames still show zero drawn triangles when every object is culled.

**Checked** The 1682 tests exercise the Arcade submission counts, measured timings and full culling. See task 1682 for build evidence.

<!-- README -->
after:   Bend individual Blockout pieces along a path with the Curve modifier.
  Scene, Game and Profiler distinguish geometry submissions from measured raster counts.

<!-- docs/USABILITY.md -->
append:
| Viewport statistics could report zero drawn triangles in a visible scene. (round 1682) | Fixed | The overlays show submissions when raster measurements are unavailable. |
