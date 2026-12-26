## 2026-12-25 (round 1316): Recover paired Unity meshes

**Asked:** Keep generated Unity assets recoverable and protect local deletions.

**Changed (task 1316)**
- A paired Unity scene can unlink a missing object or restore it on reconnect. In two-way mode, a recorded live removal can request separate confirmation in Blendity.
- Newly generated Unity meshes keep their native GUID and metadata in local Recovery when a confirmed retirement and reference checks permit cleanup. Permanent expiry needs local permission for the project retention period, seven days by default.

**Checked:** 23 disposable storage checks passed, including interrupted restore, collisions, changes and revoked expiry. Live Unity verification remains with Hub.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  Paired Unity scenes can recover unused generated meshes in the Live Link window.

<!-- docs/USABILITY.md -->
after: | Getting a scene into Blender or Unity meant exporting and importing again after every change.
| A removed Unity link could interrupt the whole pairing. | Restore on reconnect or unlink just the missing object. A live two-way request needs confirmation in both editors (round 1316). |
