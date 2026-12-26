## 2026-12-26 (round 1364): Check Live Link deletion identity

**Asked:** Close the wrong-target replay gap found in audit470b.

**Fixed (task 1364)**
- Wire verification checks the deleted object against the recorded victim across disconnects and reconnects. Driver captures also require matching sender IDs and a fresh strict driver audit during replay.

**Checked:** CPU relay and qualification tests include a changed victim with a refreshed digest. The Hub retains joined release verification.
