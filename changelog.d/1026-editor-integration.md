## 2026-12-22 (round 1026): Open Volume Groups in the Inspector

**Asked** Connect volume authoring and Play diagnostics to the editor.

**Changed (task 1026, ADRs 0202 and 0204)**
- Open Volume Groups from Window, the command palette or the Inspector. Browse and manage groups, edit profiles, pick or generate regions, inspect Play events and toggle a separate viewport overlay.
- Export or preview a native mesh companion with volume_groups manifest_export or manifest_preview and a quoted .vgmanifest path.

**Checks** Added five editor cases covering navigation, selection, Play restrictions, Undo, independent overlays, editor isolation and manifest commands. Joined execution remains pending.
