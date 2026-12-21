## 2026-12-21 (round 926): Check both faces of narrow stair gaps

**Asked** Determine whether the L stair warning indicates a physical intersection.

**Changed** The stress report compares every corner of both faces along each outward normal. It keeps the existing overlap warning and reports inconclusive clearance separately. No generated geometry changed.

**Checked** Both flagged wall and riser pairs have a positive gap within the warning distance. The two tiny faces and one unresolved region remain. Tests cover translated, coincident, touching, warped, tilted and reversed faces.
