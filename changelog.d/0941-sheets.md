## 2026-12-21 (round 941): Choose collision thickness for open surfaces

**Asked:** Give walls, fences and floors collision depth without changing their visible geometry.

**Changed (task 0941)**
- The sheet fitter builds one convex collision part per planar convex face. Thickness can extend along the face normal, against it or equally to both sides.
- The fit warns about nonmanifold connections and stops if a part might enter a protected opening. Conservative bounds can also stop a fit near a diagonal opening.

**Checked:** See task 0941 for fixture coverage and pending joined verification.
