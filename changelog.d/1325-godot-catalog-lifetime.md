## 2026-12-26 (round 1325): Release Godot catalog test objects

**Asked:** Investigate shutdown leaks after 104 successful checks.

**Fixed (task 1325)**
- Free the two disposable Undo histories after their cases return. Check that each history releases its detached wall.

**Checked:** Static ownership and coverage checks only. Hub native shutdown verification is pending. Geometry stress does not apply to fixture cleanup.
