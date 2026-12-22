## 2026-12-20 (round 871): Preview collision parts before applying them

**Asked:** Fit editable collision shapes around static geometry while keeping passages open.

**Changed (task 0871)**
- In the Inspector, Auto Colliders previews boxes, spheres and capsules, with a part limit, padding, wire outlines and sampled coverage. Check narrow openings before applying a sampled fit.
- Edit individual parts and apply the compound in one Undo step. A refit preserves matching manual changes. If the budget is too low, the fit stops without merging across empty space.
- The Inspector keeps the current Scene image after unrelated edits and refreshes collision outlines when previews change.

**Checked:** Added physics and editor fixtures for doorways, tread support, saved overrides and Undo. The keyboard test returns to Add Component before checking Ctrl+K. See task 0871 for verification status.

<!-- README -->
after:   On two-core systems, heavy automatic overlap checks after large edits wait briefly for the geometry to settle (round 669).
  [Preview automatic colliders](docs/tasks/0871-compound-colliders.md#using-auto-colliders) on a static mesh before using them in Jolt Play.

<!-- docs/USABILITY.md -->
after: | Four colour signals for two tab states
| A single box closes a doorway. | Preview Auto Colliders and inspect the gap. Increase the part limit or split the mesh if the fit is refused (task 0871). |
