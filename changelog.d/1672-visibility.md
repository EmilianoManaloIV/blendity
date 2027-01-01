## 2026-12-31 (round 1672): Check independent visibility of two decals

**Checked** Added mouse coverage for the Visible checkbox in a 320-pixel Inspector. Hiding a UV decal should restore the original surface material while the wrapped decal keeps its geometry and UVs. Showing it again should restore the baked image. Hiding the wrap should disable its renderer while the baked image stays in place. The test uses Edit > Undo to restore the wrap.
