## 2026-12-25 (round 1304): Wait for a current Godot session during the room check

**Asked:** Prevent an early reconnect capture from obscuring the texture and deletion results.

**Fixed (task 1304)**
- The live room check waits for the active peer, scene and session before counting quiet frames.

**Checked:** Ten offline controls passed and the corrected room fixture verified. Live rerun pending.
