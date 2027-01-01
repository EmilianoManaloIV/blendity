# 1667 Preserve shading on wrapped decals
- **Status:** in review
- **Authorization:** Artist requested stress and display fidelity repairs.
## Reproduction
Installed Full, GalleryMouse1653 / UVFloor1660 > Decal test > Wrapped Mesh > Freeze > Auto Conform > Surface Conforming before the Spherical refresh. Close-up shows sharp shading steps on the curved brick dome crossing the image. test.png has an authored horizontal center bar and border, but no vertical shading steps. decal_projection.cpp emit produces interpolated custom normals. meshops::append_mesh in mesh_tools3.cpp omits them during overlay assembly.
## Acceptance
Retain interpolated normals through editor assembly and fallback preview for all patches. Transform normals into local space correctly with nonuniform or reflected transforms. Preserve flat normals at sharp edges. No topology, UV, source material or general mesh join changes. Exercise final editor mesh on curved geometry, not just projection result. Validate installed UI and transfer.
## Ownership
Implementer owns src/editor/decal_editor.cpp, tests/test_decal_editor.cpp, changelog.d/1667-normals.md. Hub owns builds and mouse verification. No other edits.

## Verification
The Full candidate in GalleryMouse1653 showed a continuous gradient across the selected curved mark after deselection. The viewport retains the stripe from test.png. The two-band regression passed 5,479 checks per Windows build. The optional capture and check_normals.py matched 360 normals after coordinate conversion with maximum vector error below 0.00000007. This checks the sender and payload.
