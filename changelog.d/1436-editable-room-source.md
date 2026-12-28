## 2026-12-27 (round 1436): Verify editable room faces against the source

**Asked:** Catch a shared material or UV error in the clean import and Live Link evidence.

**Fixed (task 1436):** The patterned-room checker validates both snapshots at every editable-room phase against the checked-in room 10 cache. It checks all 22 face bindings, positions, UV0 and wound boundaries, including Office Ceiling and the concave stairs.

**Checked:** Synthetic receiver matrix. Native verification remains pending.

<!-- tools/README.md -->
replace: Compare normalized patterned-room geometry and displayed pixels across the four recipients
with: Compare patterned-room geometry and pixels across four recipients and verify editable room faces against the checked-in source
