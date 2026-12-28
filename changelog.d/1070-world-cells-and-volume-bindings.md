## 2026-12-23 (round 1070): Shared world cells and local volume bindings

**Asked:** Keep shared sensors across streamed rooms and require local effect approval.

**Added (task 1070, ADR 0218)**
- Stage scope changes with cancellation and retain dependencies until their last committed reference leaves.
- Match effective VG1 profiles against explicit local approvals before adapter selection.

**Checked:** CPU fixture and documentation checks. Native and receiver verification belongs to the joined run.

<!-- docs/ARCHITECTURE.md -->
append:
### World cells

World cell residency and local VG1 effect eligibility follow ADR 0218 in src/scene/ll125/ll125_cells.h.
