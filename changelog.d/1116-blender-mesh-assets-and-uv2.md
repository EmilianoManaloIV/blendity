## 2026-12-23 (round 1116): Blender Live Link lightmap UVs

**Asked:** Keep lightmap seams and linked mesh data when receiving meshes in Blender.

**Changed (task 1116, ADR 0055)**
- Decode a second glTF UV channel per triangle corner into Blendity UV2. Preserve linked meshes and recognize unchanged mesh replays after reopening.

**Checked:** CPU fixtures cover mirrored corners, collapsed triangles, split normals, slots, skin and shape data, replay and invalid input. Blender offline reopen requires the joined receiver.

<!-- ARCHITECTURE -->
| `bridges/blender/blendity_livelink/mesh_assets.py` | Blender Live Link stages bottom-left UV2 and tracks mesh replays (task 1116) |
