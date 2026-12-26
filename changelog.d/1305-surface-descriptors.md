## 2026-12-26 (round 1305): Skip unused Godot material surfaces

**Asked:** Avoid missing-surface warnings when a renderer keeps unused material slots.

**Changed (task 1305)**
- Send Godot descriptors for the source slots in each delivered base mesh. Keep the complete renderer slot list and refresh occupied surfaces after every base mesh replacement, even when the same geometry returns.

**Checked:** Focused CPU and local socket checks. Native Godot room and override verification remains with the Hub.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  Godot Live Link keeps unused material slots available for later geometry without applying them to unrelated surfaces.
