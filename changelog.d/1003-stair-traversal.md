## 2026-12-22 (round 1003): Walk complex Blockout stairs in Play

**Asked:** Fit stairs with simple colliders and walk both ways through all four staircases in a complex room.

**Changed (task 1003, ADR 0196 and 0204)**
- Basic Auto Colliders can fit isolated filled L stairs with boxes and spiral stairs with approximate rotated boxes.
- A PlayerController with a centered upright kinematic capsule now uses Jolt contacts, steps and floor following during Play.

**Checked:** Added fit, reload, budget, movement and wall tests. Walked straight, L, U and spiral stairs in both directions at 30, 60 and 120 Hz in a 216-piece prototype.
