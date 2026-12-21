## 2026-12-20 (round 902): Import and export mesh records

**Asked:** Reduce repeated work when opening and exporting assets.

**Changed (task 0902)**
- OBJ reading resumes after each parsed index. FBX conversion reserves mesh storage from decoded counts. ASCII point PLY reading skips metadata rows without storing them.
- GLB and glTF exports group faces or baked triangles for meshes with more than two material slots and convert UVs in temporary vertex buffers.

**Checked:** 38 checks passed per Windows configuration including sparse material slots and paired UV sets. Joined benchmarks remain open.
