## 2026-12-28 (round 1492): Preview texture and lightmap limits for a build target

**Asked:** Compare desktop, standalone VR and mobile without reducing quality when the build target is missing.

**Added (task 1492)**
- A preview names the destination and target, reports the proposed long edges in pixels and flags receiver limits. Missing or unknown targets leave both resolutions unset.

**Checked:** Static interface and fragment checks only. Joined runtime checks await Hub registration.

<!-- README -->
after: lightmaps and probes, Gaussian splats (PLY, SPZ, glTF).
The export preset preview compares texture and lightmap limits for desktop, standalone VR and mobile (round 1492).

<!-- docs/ARCHITECTURE.md -->
after: | `panoramic_direction()`, `panoramic_uv()`
| `export_presets::propose()` | `src/image/export_presets.cpp` | Suggests long edges from the target and receiver capabilities without changing preferences (round 1492). |
