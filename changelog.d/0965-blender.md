## 2026-12-21 (round 0965): Blender keeps compound collider metadata

**Asked:** Preserve compound data across Blender save and reopen.

**Changed (task 0965, ADR 0055)**
- Blender Live Link keeps versioned collider geometry, transforms and physics flags on each linked object as metadata only. Replayed older edits cannot restore removed parts.
- Live Link can reconnect after you reopen a saved Blender file in the same session.

**Checked:** Python replay and Blender 5.2.2 background save, reopen, replacement and deletion. Joined sender verification pending.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  Blender keeps compound collider data as metadata only (round 0965).

<!-- docs/ARCHITECTURE.md -->
after: | `collider_message`, `lod_message`
| `Applier.on_colliderSet` | `bridges/blender/blendity_livelink/apply.py`, `ac123.py` | Validated v2 owner metadata and replay ordering (round 0965) |
