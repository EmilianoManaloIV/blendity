## 2026-12-25 (round 1342): URP display and linear pass formats

**Asked:** Check Unity URP capture formats against the targets used for each pass.

**Changed (task 1342)** The collector accepts 8-bit sRGB display observations and requires the linear pass to match the declared 32-bit float target. Unlocked captures remain blocked diagnostics.

**Checked:** Synthetic CPU ingestion and rejection cases. Native capture and joined qualification remain pending. No editor stress path changed.
