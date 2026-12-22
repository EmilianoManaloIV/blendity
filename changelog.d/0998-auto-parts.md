## 2026-12-22 (round 0998): Fit larger Blockout compounds

**Asked:** Let complex layouts use enough collider parts to preserve usable space.

**Changed (task 0998, ADR 0196 and 0202)**
- Basic and Architecture use automatic part counts. Set Parts to zero for automatic or enter a positive budget. Scene count is automatic by default. Simulation, work and file safeguards remain active.
- Larger compounds stay local when a Live Link bridge only supports 64 parts. Older editors can reject the new counts.

**Checked:** Added regression cases for 640 columns, a continuous beam with 65 openings, scene persistence and bridge refusal.
