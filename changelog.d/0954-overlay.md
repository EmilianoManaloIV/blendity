## 2026-12-21 (round 954): Inspect Auto Collider previews in the Scene view

**Asked:** Isolate collision geometry and distinguish fit and route results without relying on colour.

**Changed (task 0954)**
- Draw the selected preview as collision wires or show depth-tested observations for coverage, excess, overlap, cost and clearance. Missing observations show Unknown.

**Checked:** Static interface and whitespace checks. Native and live viewport checks pending Hub integration.

<!-- README -->
after: - **Rig and animate**
- **Inspect Auto Colliders** in the Scene view with collision wires and labeled observations (round 954).

<!-- docs/ARCHITECTURE.md -->
after: | `editor/scene_view.cpp`
| `editor/ac123/overlay.cpp` | Draw the active collider preview after the cached picture, reading scene depth for markers (round 954) | Scene view |
