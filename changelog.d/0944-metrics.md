## 2026-12-21 (round 944): Measure collider fit across openings

**Asked:** Detect a blocked doorway even when the collider covers every face.

**Changed (task 0944, ADR 0196)**
- Compare area-weighted face samples with independent volume samples. Report excess and overlapping solid in cubic metres, sampling distances and obstructions at protected centers or route points.

**Checked:** Independent fixture arithmetic and C++ syntax checks. Joined native checks pending.
