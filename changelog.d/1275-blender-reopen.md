## 2026-12-25 (round 1275): Verify Blender material slots after reopening

**Asked:** Keep mesh, UV and material assignments stable across transfers.

**Changed (task 1275)**
- Replay the declared rig and shape data. Keep the one-material local edit case and add a second run with two named face materials.

**Checked:** Both write and read passed in separate Blender 5.2.2 processes with the 1276 fix, including shared mesh, local armature and shape, UV and face slot checks.
