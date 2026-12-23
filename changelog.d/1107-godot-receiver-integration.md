## 2026-12-22 (round 1107): Godot Live Link snapshot recovery

**Asked:** Keep a complete scene across interruptions and reconnects.

**Changed (task 1107)**
- Stage incoming snapshots outside the edited scene until the object count matches. Limit incoming frames and negotiate renderer modules for each connection.

**Checked:** The recorded Live Link fixture matches the new limits. Godot execution and live timing await joined checks.

<!-- README -->
after: Godot Live Link can replace static compound collision
  Godot keeps the previous linked scene while receiving a replacement snapshot (round 1107).
