## 2026-12-22 (round 1151): Automatic Unity lightmap override

**Asked** Allow incoming Blendity bakes to replace Unity lighting automatically with a toggle.

**Changed (task 1151)**
- Added Override Unity Lightmaps to the Unity Live Link window. The setting defaults to off per saved scene and applies to validated incoming meshes and atlas updates.
- Warn before enabling scene-wide lighting changes. Preserve native files and block automatic replacement during Unity bakes, Play mode and multi-scene editing.

**Checked** All 20 selected Unity EditMode tests passed, including invalid charts, changed atlas pixels and disabled overrides. An isolated project replay with a controlled directional conflict verified both settings, repeated imports and persistence after restarting Unity.
