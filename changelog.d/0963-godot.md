## 2026-12-21 (round 0963): Godot Live Link static collision

**Asked:** Verify that linked doorways and transformed props behave as native Godot collision.

**Changed (task 0963, ADR 0196)**
- Negotiate static sets, validate the complete replacement and group matching solids and sensors. Preserve manual children and ignore stale updates.
- Keep lights and cameras separate from generated collision when reconnecting or refreshing linked objects.
- Reject fractional owner IDs before rounding can remove another object's collision.

**Checked:** Godot 4.7.2 headless replay passed 30 checks, the 70-message smoke and native sender captures across reconnect. Live sender integration and joined suites remain pending with Hub.

<!-- README -->
after: MikuMikuDance characters; **Live Link**
Godot Live Link can replace static compound collision with native shapes and overlap areas. Configure matching layers and physics materials in the Godot project.

<!-- docs/ARCHITECTURE.md -->
after: | `collider_message`, `lod_message`
| Godot `link_colliders.gd`, `link_applier.gd` | Stage negotiated static collision by layer, mask, material and trigger before owner replacement | task 0963 |
