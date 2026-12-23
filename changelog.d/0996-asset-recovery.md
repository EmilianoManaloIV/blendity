## 2026-12-22 (round 996): Recover material files without losing edits

**Asked** Check missing, moved and replaced assets during editing and reloads.

**Changed (task 0996)**
- Assets > Refresh and the Project window Refresh action update clean native materials shared by scenes and imported prefabs. Use Materials > Duplicate as Asset if your edits conflict with a file changed outside Blendity.
- Refresh keeps the current material if a native replacement contains invalid numbers.
- A scene can reconstruct a missing material without replacing a file that returned. Project moves update axis material and toon texture paths across Undo.

**Checks** Added temporary-project regressions for recovery, prefab instances, folder moves and Undo after refreshing a renamed material. The Windows follow-up exercises FBX reimport with a matching source, persisted lilToon paths and Undo of a newly created cone.

<!-- README -->
after:   Recreated materials can be assigned at the original path
  Use Assets > Refresh after restoring or replacing a native material. Save a copy to retain local edits if the file changed outside Blendity.

<!-- docs/USABILITY.md -->
after: | A selection assignment could hide its destination
| Saving a scene could overwrite a recovered material. | Assets > Refresh picks up clean replacements. A conflicting local edit stays available to save as a copy (task 0996). |
