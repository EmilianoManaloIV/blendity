## 2026-12-21 (round 944): Measure collider fit across openings

**Asked:** Detect a blocked doorway even when the collider covers every face.

**Changed (task 0944, ADR 0196)**
- Compare area-weighted face samples with independent volume samples. Report excess and overlapping solid in cubic metres, sampling distances and obstructions at protected centers or route points.
- Prevent false excess along shared triangle edges when compilers fuse floating-point operations.
- Provide separate upper bounds in metres for profile limits, including corner displacement after padding.
- Check constant-depth arched openings against sloped collider pieces, including missing piers and solids that fill the opening.
- Preserve coplanar ramp corners when compilers fuse multiply-add operations.

**Checked:** Independent fixture arithmetic, C++ syntax checks and isolated doorway and cube probes. Joined native checks pending.
