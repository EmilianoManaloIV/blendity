## 2026-12-25 (round 1330): Unity can retry rejected atlas updates

**Asked:** Keep the session connected after Unity protects a local lighting edit.

**Fixed (task 1330, ADR 0183, 0213)**
- Unity no longer treats its own transfer rollback as an operator Undo when a local material or edited chart differs from the imported version. Restoring the lighting or geometry allows a retry.

**Checked:** Focused offline C# rollback and ownership checks passed. Live Unity replay remains pending.

<!-- README -->
after: Unity Live Link applies completed Blendity lightmaps
  After Unity refuses a lightmap update, restore the edited lighting or geometry and retry without losing local material overrides.

<!-- docs/USABILITY.md -->
after: | Getting a scene into Blender or Unity meant exporting
| Unity could demand a reconnect after rejecting a lightmap update. | Restore the local lighting or geometry and retry with the material override intact (task 1330). |
