# 1700 Match VRC Light Volume shading direction
- **Status:** in review
- **Authorization:** Owner requested complex non-static lighting and automatic fixes.
- **Requirements:** R-11
- **Decisions:** ADR 0097 Unity native coefficient order, glTF transform metadata
- **Implementation:** Implementer
- **PR:** withheld

## Goal
ArcadeLighting direct light off and package PBR after manual packing shows red on left, opposing Blendity and light at X=2. Grid and L1 were mirrored an extra time.

## Scope
|Owner|Files|
|---|---|
|Sender|src/render/light_volume_bake.cpp and .h, src/editor/livelink.cpp and light_volume_bake_ui.cpp, tests/test_lighting.cpp, tests/test_livelink.cpp, tests/artist126/probes/a126_probes_test_1201.cpp, changelog.d/1700-direction.md, this spec|
|Hub|builds and native UI tests|
|1699|Unity receiver only|

## Acceptance
- Export native Unity voxel X order, preserve validity and all L1 signs, read native Unity textures without mirroring. Preserve axes marker semantics. Keep existing file layout.
- Encode baked rotation like trs_from for existing Unity Rotation conversion. Pin asymmetric raw wire and rotation and correct invalid old test expectations with reasons. Check other assumptions and report.
- No changes to direct lighting defaults. Hub verifies in isolated Unity scene with light disabled.

## Evidence
- The Unity 3.0.1 package in the Volumes1699 scratch project consumes the native arrays in Scripts/LVUtils.cs TryPrepareLightVolumeProbeData and reads positive XYZ in Shaders/LightVolumes.cginc LV_SampleLightVolumeTex. The bridge reads vectors directly in LiveLinkLightVolumes.cs Vectors but decodes rotation via LiveLinkApplier.cs Rotation.
- src/render/light_volume_bake.cpp light_volume_to_unity and light_volume_from_unity retain native order and values. src/editor/livelink.cpp send_light_volume_bake now follows trs_from for the quaternion.
- Updated tests/test_lighting.cpp for grid and texture import, tests/test_livelink.cpp for independent native bytes and a rotated bake, and tests/artist126/probes/a126_probes_test_1201.cpp for asymmetric validity and direction. No file version or light defaults changed.
- Hub build, test execution, independent review and native directional comparison pending. Previously imported cached bakes are not rewritten automatically.

## Desktop verification
ArcadeLighting in the isolated Unity 2022.3.22f1 project with VRC Light Volumes 3.0.1. Checked the 18 x 12 x 18 bake, three textures and Bake off. The non-static Utah Teapot array used Light Volume PBR with direct lighting disabled. Before the fix, manual packing was required and the wrong side turned red. After the fix the right side lit up. A blue rebake left the red view unchanged before save, then turned the right side blue automatically. The packed receipt persisted. Disabling the volume removed the tint without altering the static window lighting. Enabling it restored blue. Turning the local point light back on added red independently.
