## 2026-12-25 (round 1303): Reject invalid Light Volume rotations

**Asked:** Fix the Windows release failure when a VRChat Light Volume bake and its starting placement share an invalid rotation.

**Fixed (task 1303)**
- Blendity now rejects rotations containing NaN or infinity before accepting or transferring a bake. Equivalent rotations with opposite quaternion signs still work.

**Checked:** A focused Windows release test of bake completion passed all 40 checks, including 12 that failed before the fix. The full native suite remains with Hub.
