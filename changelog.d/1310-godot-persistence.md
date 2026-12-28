## 2026-12-25 (round 1310): Check Godot room persistence

**Asked:** Verify the edited room survives a scene save and a fresh editor without a sender.

**Added (task 1310)**
- The Godot room probe can compare saved owners, geometry, UVs, material slots and recovered texture pixels after reopening offline.

**Checked:** Fifteen offline controls passed. Native stress workloads are unchanged. Hub editor verification remains pending.
