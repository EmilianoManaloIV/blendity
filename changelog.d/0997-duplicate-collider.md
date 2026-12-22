## 2026-12-22 (round 0997): Check colliders on duplicated groups

**Asked:** Verify copied collider ownership across history and scene loading.

**Changed (task 0997, ADR 0202)**
- Added a regression for advanced colliders on nested objects after Duplicate, Undo, Redo and reopening a scene. The original and duplicate keep separate ownership.

**Checked:** Confirmed the decoder derives ownership from the containing object. Joined runtime test pending.
