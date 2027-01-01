## 2026-12-31 (round 1706): Preserve shared decal UV edges

**Fixed** Recognize exact UV endpoint contact before evaluating the signed area. Fused arithmetic can otherwise give a shared endpoint a small nonzero area.

**Checked** Added a regression for a diagonal with unequal coordinate scales, true overlap, generated chart bounds and an invalid source image. The unchanged tiled-wall test retains its sampled brick and source preservation checks. The combined Room and decal checks passed on Windows Full (688) and Linux (709), including optimized Linux UV arithmetic.
