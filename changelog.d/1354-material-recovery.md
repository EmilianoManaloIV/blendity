## 2026-12-26 (round 1354): Missing material recovery

**Asked:** Investigate the missing material check failing on hosted builds.

**Changed (task 1354)**
- Check the complete reconstructed material file and reload its Live Link ID. Keep the separate byte comparison for the file that returned while its material had local edits.

**Checked:** Focused verification recorded in task 1354. Joined editor tests and CI remain with Hub.
