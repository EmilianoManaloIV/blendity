## 2026-12-22 (round 1048): Inspect volume groups on linked Blender objects

**Asked:** Preserve readable volume group metadata when saving and reopening Blender scenes.

**Changed (task 1048)**
- Object Properties shows group names and IDs, profile purposes and keys, and the selected object's members. The bridge stores metadata only and retires stale references during sync.

**Checked:** Python replay and Blender 5.2.2 factory background checks passed, including save and reopen, duplicate labels, owner subsets, stale cleanup and the AC2 regression suite.
