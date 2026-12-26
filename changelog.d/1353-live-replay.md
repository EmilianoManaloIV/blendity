## 2026-12-26 (round 1353): Replay strict Live Link evidence during qualification

**Asked:** Close the gap that let evidence labels stand in for verified live observations.

**Fixed (task 1353)**
- Qualification reruns the 1130 verifier with the pinned revision, gallery, strict receiver records and mandatory relay bytes. All 40 observations must agree with the reviewed report.

**Checked:** CPU qualification regressions and read-only historical replay. The Hub still needs fresh captures for the joined release revision.
