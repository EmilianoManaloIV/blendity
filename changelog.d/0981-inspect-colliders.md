## 2026-12-22 (round 981): Inspect collider edges through walls

**Asked** See collider geometry behind walls without losing the surrounding scene.

**Changed** The active object's collider shows dim edges through surfaces and bright exposed edges. Other rooms keep ordinary depth testing. Applied advanced shapes and explicit Mesh colliders have inspection outlines.

**Verification** The editor checks active and background objects, applied shapes, disabled collision and Undo depth.
