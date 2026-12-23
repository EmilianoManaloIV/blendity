## 2026-12-22 (round 1055): Offline lobby verification

**Asked:** Check saved volume groups in three packaged games and a reopened Blender scene.

**Changed (task 1055, ADR 0203)**
- Added isolated sample probes and a runner that checks updated profiles, local callbacks, unbound actions, seam weights and unchanged packaged data across launches.

**Checked:** Python harness tests, Blender 5.2.2 save and reopen, and Godot 4.7.2 headless scene playback. Joined native tests, standalone Unity, packaged Unreal and exported Godot remain pending.
