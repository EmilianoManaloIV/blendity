## 2026-12-22 (round 1102): Calibrated Unreal lighting previews

**Asked:** Carry light units, shadows, sky orientation and reflection volumes into Unreal.

**Changed (task 1102, ADR 0086)**
- Negotiated previews use world-space frames, physical light units, mobility and box reflection placement. The receiver reports assumed units, unsupported discs, missing cubemaps and native recapture needs.

**Checked:** CPU replay fixture and analytical reference only. Unreal compilation, measured falloff, visual comparison and reopen require the joined editor run.

<!-- README -->
after: Unreal Live Link accepts static Auto Collider sets
  Unreal Live Link previews calibrated lights and reflection boxes. Check the Output Log for assumed units and missing sky assets. Rebuild reflections locally (round 1102).
