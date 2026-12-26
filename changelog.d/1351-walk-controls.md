## 2026-12-26 (round 1351): Northlight stair controller probes

**Asked:** Diagnose the Unity and Godot first stair failures in the physical qualification run.

**Fixed (task 1351)** The first stair controllers exclude only their matching Walker capsule and check horizontal arrival again after collision response.

**Checked:** Offline trace and probe source checks cover signed positions, capsule matching and displacement. Native reruns remain with the Hub. No geometry stress path changed.
