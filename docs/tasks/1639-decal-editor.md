# 1637–1640 Blendity decals
- **Status:** in review
- Authorization: owner approved the 32 decal tasks, local installation after verification, no PR. See 0251.
- C 1637 owns src/scene/decal_projection.{h,cpp}, tests/test_decal_geometry.cpp. Evaluate one decal against all target meshes. Clip triangles in projector local coordinates with interpolated host UVs, material indices and world normals. Finite, stable, no host changes. Projector origin is surface patch center for planar/conform, shape center for cylinder/sphere. +Z outward, XY width/height, origin at middle of depth. Cover seam and first-hit cases, mirrored and degenerate geometry. Expose callable void run_decal_geometry_tests().
- D/E 1638 owns src/image/decal_bake.{h,cpp}, tests/test_decal_material.cpp. Check uv layout and generate optional unique UV on derived mesh. Rasterize mapped decal triangles to UV maps, or produce standalone portable map for wrapped mode. Straight alpha color, data maps, normal with height detail, AO fallback, emission, padding. Tests void run_decal_material_tests().
- B/F/G 1639 hub owns state, material setup, scene/registry, commands, Inspector, help, save integration, tests/test_decal_editor.cpp and test_main. Keep editable source, live preview, freeze, exclusion, non destructive layering, automatic fallback, commands and gestures.
- H-K/L 1640 native test lane owns tools/verification/decal127 and scratch native work. Test generated meshes and image assets in Unity, Godot, Blender and Unreal, disabled channels, saves, deletion, placement, alpha. No production project or uploads. Record verified versus blocked clearly.
- Each row has own numbered spec and fragment. Separate build slots through hub, one Linux compiler, independent review before install. Verify real UI and CLI and stress. Use scratch only.
### Combined local acceptance

In review. Local changes only, no PR. The recovered 1.2.7 editor and runtime bridges are kept alongside the original checkout. No change to VRChat defaults. A scratch world explicitly adds its own scene descriptor and pipeline.

- Windows integrated local-build/testdec.cpp runner with release app objects. Lite 8544 checks and Full 8538 checks passed. Six extra Lite assertions check capture file writes. Each editor produced a headless screenshot from its own scratch project.
- Tests in tests/test_decal_editor.cpp cover front-facing orientation, invalid targets, projection commands in both outputs, material and vertex edits, undo, save, reopen, cleanup and a superseded high-resolution preview. The coverage map found zero uncovered commands, actions or windows.
- Interactive work above 512 uses a worker for baking and PNG encoding. Explicit bake and save may still block to complete the requested output. Multiple simultaneous layers evaluate in order. Full visual coverage for all native material channels remains open.

### Final local installation

Windows release checks passed with 8,624 checks in Lite and 8,618 in Full after expanding Inspector coverage to 320, 480 and 720 pixels, including 125% scale at the two wider sizes. The independent Windows editor group passed 5,757 checks. Linux decal groups passed 8,185 geometry, 44 material and 309 editor checks. Linux editor passed 6,471 checks in the earlier combined run. The command coverage audit found no missing routes. One existing Download widget lacked a label-driven test.

Stress section decals exercised one 32-pixel source on 1, 100 and 1,000 targets. No errors or changed outputs on repeat saves. The 1,000 case took 882 ms wrapped and 867 ms projected on first save, 73 ms and 66 ms respectively on repeat. These figures do not predict the cost of large images. See local-build/verification/latest.md.

The SDK local gallery ran in the Windows VRChat client with the wrapped mesh on the left and UV layer on the right. Both showed red in the top left and cyan in the top right. The highlights differed slightly. Unity ray checks hit the wall behind the decal. Keyboard taps did not establish client traversal. Explicit scene setup includes a world descriptor, spawn, pipeline manager, layers and collision matrix. No upload. The gallery used the orientation-corrected capture before the final empty-projector suppression. The subsequent headless tests used the final capture.

The two installed executables passed hash and startup checks. The local-build folder contains rollback copies, build and test scripts and verification evidence. No PR. Remaining visual work includes an exhaustive per-channel comparison on all four destinations, the complete UI-only art exercise and verifying continuous traversal in the client.
