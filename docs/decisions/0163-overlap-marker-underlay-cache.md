# 0163: Validate the underlay before reusing overlap-marker pixels

- **Status:** accepted
- **Date:** 2026-12-03
- **Requirements:** R-05, R-07, Q-07

## Context

The overlap marker draw executes after the Scene render and the earlier Scene overlays. A warmed Scene can reuse the 3D image and still redraw every overlap ring and line. The stock pilot measured p50 of 7.2 ms for a framed marked view and 0.8 ms when markers were hidden. That trial showed exact onscreen marker pixels and unchanged offscreen pixels. Four later counterbalanced runs reproduced the cost. Pooled p95 was 0.80 ms hidden and 7.29 ms visible on-screen. The warmed rows had zero fresh Scene raster calls.

## Decision

The owner approved this decision in the Blendity Hub on 2026-12-03.

Test one bounded cache of the overlap draw. Reuse an already composited marker patch only when the current overlap result, draw inputs, clip and view match and the actual current underlay bytes match the saved pre-draw patch. On a mismatch, run the existing ordered draw on the real canvas. The initial conservative capture area is the intersection of the Canvas clip, the Scene rectangle and the real target bounds. Any tighter patch must contain every pixel the marker draw can write, including a pixel whose new value happened to equal the old value. Keep the original clip during a cold draw. Use the ordinary draw if the patch cannot be safely bounded, proven current or retained within its allocation limit.

The cache identity includes the published pair result, current Scene and edited mesh identity, world and view-projection inputs and target size, Scene rectangle, effective clip, Canvas format and dimensions, and UI marker size. Only reuse with verified Canvas transform, blend and stroke state. Earlier overlays are covered by comparing the actual destination bytes. Keep earlier overlays and subsequent UI in their current order. Do not change which pairs are drawn. Keep topology, selection, and worker state independent of the marker cache. Release cached storage when the Scene or edit context closes. Bound allocated capacities as well as the active patch, validate row strides and size arithmetic, and avoid recapturing while the view or underlay never settles.

## Consequences

A stable background can reuse the original integer alpha-blended result without recomputing every marker pixel. Equality checks and patch copies add bounded CPU and memory work. A background change can require a full overlay draw. Two full 1280 by 720 ARGB patches require about 7.03 MiB before spare capacity. Measure compare, copy and exclusive fallback work along with peak memory. Check ordinary, small and offscreen paths and reject the candidate if recurring control regressions offset the framed gain.

A standalone transparent overlay would move blending to a later composition pass. Integer rounding and overlap order could change the output. Projected-geometry reuse can preserve that order, but the existing pilot suggests that the framed pixel draw is the larger cost.

Sources: [ADR 0040](0040-overlap-check-reused-local-background.md) · [ADR 0162](0162-coalesce-heavy-edit-overlap-scans.md) · [Task 0677](../tasks/0677-overlap-marker-reuse.md) · [Canvas blend](../../src/render/canvas.h)
