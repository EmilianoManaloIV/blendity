## 2026-12-25 (round 1309): Check Unity room persistence offline

**Asked:** Verify destination persistence after texture recovery and staircase deletion.

**Added (task 1309)**
- The optional Unity room trial saves the actual scene and compares a separate offline editor load against the live mesh, UVs, materials, maps and ownership. The original captures remain available.

**Checked:** Offline room controls passed. Native Unity verification awaits a reserved Hub run. Geometry stress does not apply to this probe.
