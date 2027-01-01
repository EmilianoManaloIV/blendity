# 1686 Preserve Glass visibility in glTF
- **Status:** in review
- **Authorization:** Owner requested cross-engine fidelity testing and immediate fixes. Local only.
## Acceptance
Glass and Frosted Glass appear opaque in direct glTF output when alpha defaults to 1. Export both as BLEND using the existing Live Link roughness approximation in src/editor/materialwire.h. Respect authored lower opacity. Preserve opaque, masked and ordinary transparent behavior. Do not change source materials or impose editor dependencies on scene. Pin actual glTF and GLB outputs. No new extension.
## Ownership
|Role|Paths|
|---|---|
|Implementer|src/scene/export.cpp, tests/test_assets.cpp, this spec and changelog.d/1686-glass.md|
|Independent test engineer|same test after implementation|
|Reviewer|read only|
|Hub|builds and UI|
No overlap with 1685. Hub owns all builds.

## Implementation and verification
The direct exporter and GLB writer share `material_json` in `src/scene/export.cpp`. The Glass presets in `src/scene/material.cpp` use alpha 1 and roughness 0 or 0.35. The exporter now writes BLEND and uses the same opacity approximation as `glass_for_link` in `src/editor/materialwire.h` when alpha is 1. A lower alpha passes through unchanged. The adjustment is local to serialization.

The 1686 test in `tests/test_assets.cpp` reads the JSON of both exports. It checks the two presets, clamped roughness, authored opacity including zero, source preservation, and Solid, Cutout and Transparent controls. The hub owns the build and test results.
Review follow-up approved for dispatch. Clamp serialized roughnessFactor to [0,1] for out-of-range materials and assert both formats, preserving the original value in memory.
Independent review approved after clamping exported roughness. Windows Full and Lite passed 132 focused checks each. Linux covered the same cases plus Live Link glass presets. See local-build/verification/audit1650/*1686*log. Baseline desktop GLB had opacity 1 and no alphaMode. Unity ArrayRooms1684 material 1545879170 used Transparent with alpha 0.15 on all three windows. Local VRChat Build and Test showed the lit interior through the pane grid.
