## 2026-12-22 (round 1018): Blend effects across shared doorways

**Asked:** Keep a group effect steady across a shared doorway and restore the underlying setting on exit.

**Added (task 1018)**
- The blend calculation finds exposed walls across grouped boxes and convex regions. Partially covered walls retain their exposed edges.
- Each channel layers higher priorities over lower ones. Smaller group IDs win ties. Effects can ease in and out or cut immediately.

**Checked:** Focused coverage includes the lobby path, rotated doorways, convex joins, partial openings, overlapping floors and transitions at 30, 60 and 120 Hz.

<!-- README -->
after: Preview Auto Colliders across objects
Volume Groups blend effects across adjoining axis-aligned boxes without fading at shared doorways (round 1018).

<!-- docs/ARCHITECTURE.md -->
after: | `ColliderComponent` (`scene/scene.h`)
| `vg124::union_depth`, `vg124::blend_channel` (`scene/vg124/blend.*`) | Distance to exposed convex faces and per-target, per-channel fades over live settings | Volume priority and spatial influence | task 1018 |
