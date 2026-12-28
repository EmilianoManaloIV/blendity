## 2026-12-26 (round 1350): Unreal Northlight controller probe

**Asked:** Investigate stationary Unreal stair tracks in the volume sandbox.

**Fixed (task 1350)** Run the probe in a temporary game world with a flat-ground control. Reuse received static mesh collision for the stairs and require actual grounded travel. Save the control separately in unreal-flat.txt.

**Checked:** Focused offline regression checks cover the probe contract. Hub still needs to build and run the native probe. No geometry changes.
