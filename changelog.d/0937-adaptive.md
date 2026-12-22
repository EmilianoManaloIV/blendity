## 2026-12-21 (round 937): Refine Auto Collider box candidates near surfaces

**Asked** Keep narrow architectural openings and identify features too small for the chosen sampling scale.

**Changed** The adaptive candidate fitter splits at wall planes and refines cells near sloped geometry. It reports uncertain samples and discards incomplete fits when a limit is reached.

**Verification** The isolated parity check compared 51 cell centres with the reference meshes. Joined native checks remain pending.
