## 2026-12-25 (round 1320): Unity keeps exact UV2 charts across lightmap updates

**Asked:** Fix rejected page updates when Unity receives both lightmap formats.

**Fixed (task 1320, ADR 0183, 0213)**
- After Unity commits an atlas chart, supplemental mesh deliveries for that owner can no longer round its UV2 values or detach the page before validation. Other owners can still use legacy lightmaps.

**Checked:** Nine offline C# checks passed. Unity replay and live verification pending.

<!-- README -->
after: Unity Live Link applies completed Blendity lightmaps
  Unity keeps exact atlas UV2 coordinates when a page changes and both lightmap formats arrive.

<!-- docs/USABILITY.md -->
after: | Getting a scene into Blender or Unity meant exporting
| Unity could reject a lightmap update when the same object received both lightmap formats. | Unity keeps the atlas chart and checks local edits before replacing the page (task 1320). |
