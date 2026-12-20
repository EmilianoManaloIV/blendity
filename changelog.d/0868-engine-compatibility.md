## 2026-12-20 (round 868): Keep doorways open across engine bridges

**Asked:** Preserve fitted collision shapes across export, edits and reconnects.

**Changed (task 0868)**
- Live Link sends individual collision parts to Unity, Godot and Unreal. Blender keeps the compound as metadata. Older receivers see no single shape across the opening.
- Export skips the compound when the exported mesh differs from the fit. To include shapes fitted after modifiers, enable Apply Modifiers.

**Checked:** Blender 5.2 replay passed with 70 messages and 23 objects. Unity replay requires an active Editor license. See the task record for additional platform checks.
