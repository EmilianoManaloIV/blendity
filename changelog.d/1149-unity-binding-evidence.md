## 2026-12-22 (round 1149): Unity lightmap assignment diagnostics

**Asked** Confirm whether received lightmaps actually bind to a Unity renderer.

**Changed (task 1149)**
- The Unity receiver reports applied pages and the renderer slot. When guarding an existing assignment, it identifies the object, slot, color page and texture scale and offset.

**Checked** The guard still leaves the current lighting assignment intact.
