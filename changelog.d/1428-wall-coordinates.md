## 2026-12-26 (round 1428): Blender wall transfer verification

**Asked:** Verify the movement of a wall after Live Link refresh.

**Fixed (task 1428)** Compare wall coordinates numerically across reconnect, refresh and offline reopen. Reject nonfinite values and require exactly 250 mm of movement.

**Checked:** Three CPU tests passed. The recorded Blender wall now passes replay. The same replay still rejects the missing Unreal owner.
