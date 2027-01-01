## 2026-12-31 (round 1704): Parse decal numbers on macOS

**Fixed** Decal commands use the bundled number parser on all platforms. The editor accepts decimal and scientific notation and checks the original digits and exponent for whole-number settings.

**Checked** Added command tests for valid values, malformed input, range limits and unchanged undo history after a rejected entry. Windows Full and Linux each passed 6,186 decal editor checks (win1704.log and audit1650/linux1704.log). An independent decimal comparison matched 2,652 cases. macOS CI remains pending.
