## 2026-12-22 (round 979): Specify the shapes used by Play tests

**Asked** Require collider components for contact, including on existing meshes.

**Changed** Declared contact geometry on test floors, posed characters, moving boxes and stress scenes. Older projects that relied on automatic mesh contacts need explicit colliders.

**Verification** The existing landing, stacking and opening checks retain their original tolerances.
