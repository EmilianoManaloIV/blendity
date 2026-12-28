## 2026-12-22 (round 1150): Blendity lighting in a Unity scene copy

**Asked** Resolve conflicts with existing Unity bakes while preserving the original scene.

**Changed (task 1150)**
- Added an explicit scene copy command for Built-in and URP. The copy detaches native lighting and allocates separate linked mesh assets on sync.
- Track unchanged linked lights in the copy across bake changes and editor restarts. Keep local edits protected.

**Checked** Unity 2022.3.22f1 replay reproduced a protected assignment. The copy accepted a 1024 by 1024 page, restored UV2 and Mixed Subtractive direct lighting, and accepted an intensity edit after a fresh editor launch. This checks assignment, not rendered output.
