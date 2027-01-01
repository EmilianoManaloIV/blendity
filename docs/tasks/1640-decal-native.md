# 1637–1640 Blendity decals
- **Status:** in review
- Authorization: owner approved the 32 decal tasks, local installation after verification, no PR. See 0251.
- C 1637 owns src/scene/decal_projection.{h,cpp}, tests/test_decal_geometry.cpp. Evaluate one decal against all target meshes. Clip triangles in projector local coordinates with interpolated host UVs, material indices and world normals. Finite, stable, no host changes. Projector origin is surface patch center for planar/conform, shape center for cylinder/sphere. +Z outward, XY width/height, origin at middle of depth. Cover seam and first-hit cases, mirrored and degenerate geometry. Expose callable void run_decal_geometry_tests().
- D/E 1638 owns src/image/decal_bake.{h,cpp}, tests/test_decal_material.cpp. Check uv layout and generate optional unique UV on derived mesh. Rasterize mapped decal triangles to UV maps, or produce standalone portable map for wrapped mode. Straight alpha color, data maps, normal with height detail, AO fallback, emission, padding. Tests void run_decal_material_tests().
- B/F/G 1639 hub owns state, material setup, scene/registry, commands, Inspector, help, save integration, tests/test_decal_editor.cpp and test_main. Keep editable source, live preview, freeze, exclusion, non destructive layering, automatic fallback, commands and gestures.
- H-K/L 1640 native test lane owns tools/verification/decal127 and scratch native work. Test generated meshes and image assets in Unity, Godot, Blender and Unreal, disabled channels, saves, deletion, placement, alpha. No production project or uploads. Record verified versus blocked clearly.
- Each row has own numbered spec and fragment. Separate build slots through hub, one Linux compiler, independent review before install. Verify real UI and CLI and stress. Use scratch only.


## Native evidence

The receiver harness lives in tools/verification/decal127. Its synthetic fixtures exercise a bent surface, RGBA with a half-transparent boundary, shared host material isolation and lightmap UVs. Its capture path replays unchanged sender packets. The first capture exposed a missing texture on move in Godot and Unreal. The Unreal observer read an empty mip and crashed in that run. It now checks that mip storage exists before accessing it. The corrected sender delivered a fresh base texture. Blender displayed an orientation problem in the first camera frames. The corrected capture shows matching quadrants in both modes and moves the mark 29 pixels right in each 360-pixel frame.

- Unity 2022.3.22f1 EditMode passed the synthetic test and the planar capture. Evidence in C:/bdwork/native/native1640-kcben8a3/unity/result.xml and C:/bdwork/native/native1640-z4d4b0wy/unity/result.xml. The latter directory contains six PNG views. The harness uses an isolated project with the standard Unity licensing profile.
- Blender 5.2.2 passed the synthetic and planar tests, including reopening a saved file after removal. C:/bdwork/native/native1640-5ad0qb1u/blender/native.log and six PNG views. The camera used CPU Cycles.
- Godot 4.7.2 passed 82 synthetic checks and 45 planar checks. C:/bdwork/native/native1640-hl06bec8/godot/native.log and C:/bdwork/native/native1640-dn5y5hp9/godot/native.log. The synthetic run logged a dummy renderer null-material diagnostic at teardown. A standalone in-place texture update in the headless dummy renderer returned the old pixels. The saved capture used a distinct texture key and the observed host pixel hash changed. The corrected capture had no renderer errors.
- Unreal 5.8 passed the synthetic and captured local socket tests. C:/bdwork/native/ue/replay-wz0j4xfj/report/index.json and C:/bdwork/native/ue/replay-zqt1goiw/report/index.json. Each recorded three warnings about deferred textures and zero errors. The synthetic test inspected mip pixels and blend modes under the null renderer. The tests used a scratch plugin build and disposable maps.

The native evidence covers planar placement, movement and removal plus a synthetic bent mesh. Full visual parity across all projection modes and all eight channels remains open. The capture included one empty projector object without geometry.


## Final transfer confirmation

The hub approved a final rerun using the corrected wire. Verify exactly three visible objects on placement and two after removal. Keep the final native run headless and disable camera rendering.


The final wire contains 17 placement frames, four move frames and three removal frames. The scene has Wall, Decal mark and Plaque on placement. The move updates geometry and pixels. The removal restores Plaque and deletes Decal mark. The earlier empty projector is absent. Unity, Blender and Godot checked the receiver object counts directly. The Unreal socket harness verified the source object list before replay and checked the overlay removal and surviving host in the native editor.

- Unity 2022.3.22f1 passed one EditMode case in C:/bdwork/native/native1640-rxx7izhz/unity/result.xml.
- Blender 5.2.2 passed the replay and reopened the saved projection host in C:/bdwork/native/native1640-9ue_i45s/blender/native.log.
- Godot 4.7.2 passed 42 checks without errors in C:/bdwork/native/native1640-co7x1buo/godot/native.log.
- Unreal 5.8 passed one automation case with three deferred texture warnings and zero errors in C:/bdwork/native/ue/replay-4kg3ws9x/report/index.json.

These final runs used the headless switch. Earlier visual results cover the orientation repair. The final wire hashes are recorded in C:/bdwork/native/1640-wire.sha256.
