## 2026-12-26 (round 1369): Verify the Unity diagnostic display path

**Asked:** Measure effective exposure and transfer on the frozen Mansion shot.

**Changed (task 1369, ADR 0216)**
- Calibrate the URP float camera with isolated clears and a double-gain control. Derive and decode-check the diagnostic display PNG from one scene readback. Keep ordinary captures unchanged.

**Checked:** Eight CPU checks passed and the editor assembly compiled against Unity 6000.6.7f1. No geometry stress applies. Hub owns native checks and paired runs.
