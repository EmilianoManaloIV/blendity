## 2026-12-31 (round 1661): Immediate UV decal previews

**Fixed** Project to UV and Bake now refresh the surface texture in the viewport. Removing the decal after editing the finish also refreshes the restored surface.
**Checked** The desktop reproduction in UVFloor1660 showed a blank floor until reopening the scene. Added a regression that reads the rendered material's texture after each change. Build and execution are pending with the Hub.

<!-- README -->
append:
UV decal previews refresh when a layer is baked or removed.

<!-- docs/USABILITY.md -->
append:
| Baked decal invisible until reopening a scene | Fixed | Refresh the affected material after baking and restoring its maps. |
