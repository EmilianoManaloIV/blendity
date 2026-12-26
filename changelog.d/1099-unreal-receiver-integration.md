## 2026-12-23 (round 1099): Unreal Live Link follows the active editor level

**Asked:** Keep preview actors separate from saved work and negotiate receiver features.

**Changed (task 1099)**
- Reconnect after Play or a level change. Reuse transient previews by receiver ownership so copied tags on native actors do not transfer control.
- Check the active level, lock, sync and unsaved changes before running explicit editor actions. Advertise registered preview handlers and check their connection, scene and session.

**Checked:** Portable session fixtures and isolated editor procedures under tools/ll125/tests/1099. Joined compilation, replay and editor checks pending.

<!-- README -->
after: Unreal Live Link accepts static Auto Collider sets with per-owner channel and trigger settings (round 964).
Unreal Live Link reconnects on level changes and checks for unsaved work before baking volumes (round 1099).
