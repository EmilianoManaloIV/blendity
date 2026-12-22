## 2026-12-21 (round 0960): Check Auto Colliders before writing model files

**Asked:** Identify omitted parts and catch stale geometry and unsupported collision properties before export.

**Changed (task 0960, ADR 0196)**
- Check installed compounds against the evaluated mesh, modifier mode, exported geometry and engine names. Cancel the model write with owner and part IDs on failure.
- Compare decoded AC2 shape bounds in world space and generate named static convex meshes for OBJ, FBX and glTF. Curved shapes use polygon approximations. Moving, trigger, material and nondefault filter settings require a different transport.

**Checked:** Clang syntax checks and independent static checks. Editor wiring, native export tests and receiver verification remain with the Hub.
