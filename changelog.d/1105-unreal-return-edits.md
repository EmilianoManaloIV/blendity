## 2026-12-22 (round 1105): Propose generated Unreal actor changes

**Asked:** Return supported changes to Blendity for review while protecting local work.

**Changed (task 1105, ADR 0055)**
- Added an explicit selected-actor proposal for peers that supply edit bindings. It compares local transforms, parent, attached light or camera settings and dynamic material colour against field revisions. Changed meshes and unmanaged actors require a refresh. Existing snapshot export stays separate.

**Checked:** Python axis round trips and source inspection. Joined Unreal build, host transport and live review remain pending.

<!-- README -->
append:
Unreal can propose selected generated actor changes when the connected host supplies edit bindings (round 1105).
