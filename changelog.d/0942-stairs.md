## 2026-12-21 (round 942): Stair and ramp collider candidates

**Asked:** Preserve stair treads and landings and offer ramp conversion by choice.

**Changed (task 0942, ADR 0196)**
- Added a detached fitter for closed rectangular steps, straight extrusions and ramps. Opt-in conversion slopes each regular flight separately, leaving flat turns and raised bases intact.

**Checked:** An isolated Clang probe checked part counts and types for the normal and high stair and the two ramp fixtures in both modes, plus landing heights on L and U stairs. Joined native tests and route checks await Hub verification.
