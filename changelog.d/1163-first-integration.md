## 2026-12-25 (round 1163): Check a room transfer in an isolated Unity project

**Asked:** Check whether the ceiling recovers after a missing texture and the editable room survives stair deletion.

**Added (task 1163)**
- A disposable room transfer runner and verifier compare Unity mesh ownership, submesh assignments, texture pixels, staircase cleanup and rendered frames against a flat control.

**Checked:** Fourteen Windows verifier tests passed with generated source data and synthetic receiver records. The probe compiled against Unity 2022.3 and prior bridge assemblies. Live editor and joined checks remain pending. This tooling change adds no product stress workload.

<!-- tools/README.md -->
append:
## Unity room smoke

Use [the room smoke instructions](artist126/hub/room/README.md) to check missing-texture recovery, mesh ownership, rendered ceiling pixels and stair deletion in a disposable Unity project (round 1163).
