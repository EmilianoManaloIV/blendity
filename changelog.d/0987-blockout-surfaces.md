## 2026-12-22 (round 0987): Assign Blockout surfaces independently

**Asked:** Assign materials and texture scale to specific walls, faces and room components.

**Changed (task 0987, ADR 0206)**
- A piece can override texture size by component or source face. Interior walls and the outside of the shell keep separate assignments. Coplanar surfaces can retain material boundaries.

**Checked:** Added core regression checks. Joined editor and native runs pending.
