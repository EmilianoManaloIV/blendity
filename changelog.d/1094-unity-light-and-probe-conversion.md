## 2026-12-22 (round 1094): Unity lighting and probe preview

**Asked:** Import light units, area shapes and shadow settings and preview irradiance without replacing the project's bake.

**Changed (task 1094, ADR 0116, 0183 and 0197)**
- Unity Live Link converts negotiated lights, warns about approximate intensity and area bakes, and offers a separate realtime reflection capture action.
- Matching Unity probe layouts can preview imported SH on a temporary copy. Restore previous probes ends the preview.

**Checked:** CPU photometry and Unity API diagnostics. Joined editor and renderer checks remain with the Hub.

<!-- README -->
after: Unreal Live Link accepts static Auto Collider sets
Unity Live Link can preview imported SH on a matching baked probe layout and request a separate realtime reflection capture (round 1094).
