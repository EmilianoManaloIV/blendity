## 2026-12-27 (round 1451): Keep Unity materials through mesh refreshes

**Asked:** Investigate disappearing reusable materials in the mirrored checker transfer.

**Fixed (task 1451)**
- Unity keeps the applied reusable material when an ordinary mesh or lightmap chart refreshes the same submesh slot. A new material message still updates the surface.

**Checked:** Offline transfer payload and receiver path checks on both branches. Native replay remains pending.
