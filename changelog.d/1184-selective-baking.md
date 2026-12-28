## 2026-12-25 (round 1184): Selective material baking

**Asked** Selective material baking for Live Link.

**Changed (task 1184)**
- Refresh only the edited surface and adjoining seam charts. Keep the last complete batch on cancellation, failed rendering or a newer edit.

**Checked** The focused material group passed on Windows. Joined editor and receiver checks remain pending.

<!-- docs/ARCHITECTURE.md -->
after: | `tests_round382`
| Selective material baking | src/editor/artist126/material/a126_material_bake.h | Refresh only the edited surface and adjoining seam charts. Keep the last complete batch on cancellation, failed rendering or a newer edit. |
