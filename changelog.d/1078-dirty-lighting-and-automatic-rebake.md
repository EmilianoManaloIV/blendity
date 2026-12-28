## 2026-12-22 (round 1078): Automatic lighting updates after edits

**Asked:** Keep indirect lighting current across rooms and avoid repeated bakes while editing.

**Changed (task 1078, ADR 0010)**
- Auto Generate waits for a quiet second and respects cancellation until lighting inputs change. Imported Unity lighting stays protected.
- A changed sky direction or Gaussian splat can invalidate lighting throughout the scene. A superseded bake leaves the prior result in place.

**Checked:** CPU timer simulation and source review. Joined editor and GPU checks pending.

<!-- README -->
after: lightmaps and probes, Gaussian splats (PLY, SPZ, glTF).
  Auto Generate waits one second after lighting edits settle and respects cancellation (round 1078).
