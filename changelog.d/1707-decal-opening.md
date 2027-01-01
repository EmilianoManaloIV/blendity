## 2026-12-31 (round 1707): Place the test window inside the decal

**Fixed** The architectural decal test now sets the window centre explicitly. Automatic placement had already moved it clear of the door, so adding a second offset placed most of the window beyond the sign.

**Checked** Linux job 164361935031 measured 1.90 square metres through the door and clipped window, then 2.62 after the resize. These match the recorded positions. The corrected test checks both opening positions and both sides of the wall after resizing. The combined Room and decal checks passed on Windows Full (688) and Linux (709), including optimized Linux UV arithmetic.
