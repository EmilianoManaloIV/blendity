## 2026-12-29 (round 1554): Join pieces inside the original Blockout

**Asked:** Keep the two stair-base boxes inside the basement, like joined rooms.

**Changed (task 1554, ADR 0244)**
- Ctrl+J and Blockout Tools group nested and sibling pieces under the same Blockout. A gold cross previews the origin of the selection. Selections spanning different owners identify the conflict before any move.
- Preview likely detached joins, choose a destination and review affected surfaces before applying a repair. Cancel leaves the scene intact.

**Checked:** See task 1554 for scratch project, keyboard, geometry and recovery checks.

<!-- README -->
after: - **Block out** rooms and buildings
  join selected pieces under their original Blockout and preview repairs for older joins,
