## 2026-12-31 (round 1676): Preserve lights on meshes in Unity

**Fixed** Live Link could drop a light attached to a mesh. Unity now keeps the light and its placements on the existing object through a scene reload. Removing the source light retires the linked components while protecting local edits.

**Checked** Task 1676 records the Unity EditMode and sender checks.

<!-- docs/USABILITY.md -->
append:
| A light on a mesh could disappear in Unity. (round 1676) | Fixed | Save the scene to update the light on its existing mesh object. |
