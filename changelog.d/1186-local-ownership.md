## 2026-12-25 (round 1186): Protect local material changes

**Asked** Protect local material changes for Live Link.

**Changed (task 1186)**
- Require matching ownership, shader state and revision before replacing generated materials. Repair a verified empty legacy placeholder only with a valid textured replacement.

**Checked** The focused material group passed on Windows. Joined editor and receiver checks remain pending.

<!-- docs/ARCHITECTURE.md -->
after: | `tests_round382`
| Protect local material changes | src/editor/artist126/material/a126_material_ownership.h | Require matching ownership, shader state and revision before replacing generated materials. Repair a verified empty legacy placeholder only with a valid textured replacement. |
