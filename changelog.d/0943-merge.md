## 2026-12-21 (round 943): Simplify collider fits without filling openings

**Asked:** Reduce redundant collision parts while keeping passages clear.

**Changed (task 0943)**
- Added a simplification step for detached proposals. It removes proven redundancy and joins axis-aligned boxes only when the resulting box covers exactly the same space.
- Preserved manual parts, locks and different collision settings. If the fit still exceeds the requested limit, the step returns an explanation and no partial result.

**Checked:** Added tests for narrow gaps, doorways, deterministic reduction and the 64-part ceiling. Integrated execution remains pending.
