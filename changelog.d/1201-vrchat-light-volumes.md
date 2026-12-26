## 2026-12-26 (round 1201): Check VRChat Light Volume bakes before transfer

**Asked:** Check the Unity package and the source bake's voxel grid, placement and identity before replacing a light volume bake.

**Changed (task 1201, ADR 0097)**

- Capture the volume's world transform and resolved voxel grid when lighting starts, then bind its completed native SH payload to the source owner and scene lighting key.
- Check the receiver's lighting and volume capabilities together. Surface package, placement and payload failures so the receiver can retain its last working bake.
- Keep the existing LightVolumes.bin reader and the package's native custom bake path. A loaded bake without placement provenance remains available for preview and needs a new Blendity bake for a verified transfer.

**Checked:** Focused coverage checks both capability flags, package diagnostics, nested transforms, adaptive grids, cancelled and changed data, the ADR 0097 binary order and existing BLVS v2 files. Joined transport and real Unity verification are pending.

<!-- README -->
after: Unity Live Link applies completed Blendity lightmaps
Unity Live Link verifies a VRChat Light Volume's source bake and requires compatible package support before sending it (round 1201).

<!-- docs/USABILITY.md -->
after: | Light Probe Groups need to follow probe edits in a linked scene.
| A linked VRChat Light Volume has no verified bake or the Unity package is incompatible. (round 1201) | Confirm red.sim.lightvolumes 3.0.1 support in Unity. Generate Lighting in Blendity again after changing the volume's placement, grid or scene lighting. |

<!-- docs/ARCHITECTURE.md -->
after: | `LightVolumeSH`, `light_volume_fit`
| `begin_light_volume_bake`, `finish_light_volume_bake`, `validate_light_volume_transfer` (`editor/artist126/probes/a126_probes_1201.cpp`) | Capture provenance for a native light volume bake and check the current placement, voxel grid, owner, scene lighting and Unity package capabilities before sending through the ADR 0097 transport. | task 1201 |
