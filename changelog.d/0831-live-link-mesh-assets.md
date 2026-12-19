## 2026-12-19 (round 831): Unity Live Link saves mesh files

**Asked:** Make received meshes available in the Unity project's Assets folder.

**Changed (task 0831, ADR 0178)**
- Unity bridge 1.1.1 stores a native mesh asset per object and LOD in `Assets/Blendity Live Link/Meshes/`.
  Reconnecting to a saved scene reuses the assets. Removing an object keeps its files.

**Checked:** See task 0831 for the Unity bridge checks and limitations.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  Unity saves linked meshes under `Assets/Blendity Live Link/Meshes/`.
