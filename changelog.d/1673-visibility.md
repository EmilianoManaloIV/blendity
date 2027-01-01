## 2026-12-31 (round 1673): Hide saved wrapped decals in Unity

**Fixed** Hiding or disabling a wrapped decal could leave the old graphic visible in Unity. Live Link now updates the existing renderer on save and reconnect. Unity keeps the GameObject active when only the graphic is hidden. Receivers that use object visibility temporarily move visible children to world coordinates. Unity also follows the MeshRenderer checkbox on ordinary meshes while keeping their colliders active.

**Checked** Paired saved-scene regression and gallery checks are recorded in task 1673.

<!-- docs/USABILITY.md -->
append:
| A hidden decal remained visible on a Unity mesh after saving. (round 1673) | Fixed | Save the scene after changing Visible to update the existing renderer. |
