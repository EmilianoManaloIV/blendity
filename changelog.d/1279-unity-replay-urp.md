## 2026-12-25 (round 1279): Activate URP in the Unity world replay

**Asked:** Resolve the missing Volume in the Unity replay.

**Fixed (task 1279)**
- The disposable world project now selects a Universal Render Pipeline asset before replay. The avatar project keeps Built-in rendering. Both projects retain their existing scene assertions.

**Checked:** Mock runner checks passed for fixture isolation, repeated runs and failed pipeline setup. Unity 2022.3 world replay passed RecordedSessionLeavesTheScene with the URP Bloom and exposure checks. The latest headless URP run had 40 passes and two skips. Native editor stress does not apply to the test fixture.
