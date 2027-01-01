## 2026-12-31 (round 1700): Keep VRChat Light Volume shading on the correct side

**Asked:** Match the direction of the baked red light in the Unity and Blendity arcade views.

**Fixed (task 1700, ADR 0097)**
- Preserve the voxel columns, directional coefficients and validity data on export and import. Convert the baked rotation using the same convention as the volume transform.

**Checked:** Added asymmetric voxel, texture and rotation regression checks. Hub execution and native retest pending.

<!-- README -->
after: Unity saves linked meshes under
  Live Link preserves the direction of baked VRChat Light Volumes in Unity (round 1700).

<!-- docs/USABILITY.md -->
after: | A baked Light Volume never showed
| A baked light on the right lit the left side in Unity. (round 1700) | Live Link keeps the volume grid and directional lighting aligned with the scene. |
