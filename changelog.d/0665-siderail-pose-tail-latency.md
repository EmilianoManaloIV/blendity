## 2026-12-03 (round 665): Reduce transparency refresh and mesh expiry stalls

**Asked:** Keep SideRail IK and FK responsive when the viewport refreshes transparent rows or retires aged meshes.

**Changed (task 0665)**

- Keep sorted transparency corners when fresh jobs reproduce the previous triangle order and the same instance offsets and vertex data. Rebuild the pack for unsupported inputs and keep the forced reference gather independent.
- Retire unused ordinary meshes before the eligible asynchronous Scene submission. The age sweep can settle earlier work while leaving the current scene to submit normally.

**Checked:** Native Vulkan passed 449 focused checks for exact packed corners, pixels and mesh lifetime. Release app and tests built on Windows and Ubuntu WSL. GPU, editor and animation groups passed in all three local configurations. Two joined replays accepted all 9,600 movements with one spring step per movement. Eleven SideRail intervals outside expiry missed 16.67 ms.

<!-- docs/PERFORMANCE.md -->
append:
## Round 665 — avoid repeat transparency packing and a fresh scene fence

Fresh transparency jobs prove whether the previous corner packing can serve the refreshed rows. On SideRail, scheduled refreshes previously sorted 24,419 triangles and packed 73,257 corners even when Vulkan kept the existing GPU upload. The scheduled transparency stage fell from a median 1.87–1.91 ms to 0.41–0.46 ms on the measured SideRail runs. Due ordinary meshes below the memory budget retire before an eligible asynchronous Scene submission. All SideRail expiry and following intervals met 16.67 ms in the joined runs. Q-07 remains open for the remaining intervals.
