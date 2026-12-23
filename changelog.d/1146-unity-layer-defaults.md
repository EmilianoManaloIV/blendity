## 2026-12-22 (round 1146): Unity colliders respect project layer defaults

**Asked** Fix missing box colliders when Unity projects disable collision between some layers.

**Changed (task 1146)**
- The default Auto Collider mask follows the Unity project collision matrix. Conflicting custom masks still reject the set.
- Live Link reports the receiving scene, object and counts of active solid and trigger boxes.

**Checked** Five Unity 2022.3.22f1 EditMode tests passed with restricted layer settings, including trigger changes, a box raycast and a 156-part compound.
