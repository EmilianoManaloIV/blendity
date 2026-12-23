## 2026-12-22 (round 1120): Blender comparison captures

**Asked:** Compare EEVEE and Cycles through a shared camera while preserving local work.

**Added (task 1120, ADR 0216)**
- Explicit background capture on a temporary scene with horizontal camera fit, locked view, optional constant world and mist composite. Store hashed linear HDR and display RGB crops separately.

**Checked:** Python profile and buffer checks. Blender engine and joined visual checks pending.

<!-- docs/ARCHITECTURE.md -->
after: | `Editor::livelink_write_discovery`
| `compare_capture.capture`, `look.configure` (Blender bridge) | Explicit Blender 5.2 background capture, disposable scene and camera, linear and display comparison records (round 1120) | Blender native render and compositor | ADR 0216 |
