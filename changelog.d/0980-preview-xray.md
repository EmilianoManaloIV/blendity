## 2026-12-22 (round 0980): Inspect collider previews through walls

**Asked:** Show the shape of collision inside a mesh without hiding the scene.

**Changed (task 0980, ADR 0202)**
- Advanced preview starts in X-ray. Exposed edges appear brighter than hidden edges. Red indicates solid shapes and green indicates trigger volumes. Choose Collision only for an isolated view or hide the preview to inspect the scene.

**Checked:** Added depth, clipping, visibility and selected saved wire checks. Integrated tests pending.
