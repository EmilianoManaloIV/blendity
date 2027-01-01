# 1650 Application access and interoperability audit
- **Status:** in review
- **Authorization:** Owner goal to exercise all tools, fix failures and clean stale tests. Keep distribution local pending weekly threshold. No VRChat upload.
- **Decisions:** ADR 0033, 0251, 0252
## Ownership and acceptance
| Lane | Files | Acceptance |
| --- | --- | --- |
| UI tests | tests/test_editor.cpp | Use real UI actions on Libraries Download... on Lite in scratch, check disabled and enabled behavior safely without downloading or modifying the machine. Identify any narrow width failures. |
| Transfer | C:/bdwork/transfer1650 only | Use native Blender to create a material and UV mapped asymmetric mesh, import through Blendity and compare output with original. Record evidence and engine handoff. |
| Inventory | C:/bdwork/matrix1650 only | Map the actual commands, windows and tests to UI journeys. Identify gaps for review and next work. |
| Hub | docs/tasks/1650*, changelog.d/1650*, local-build, scratch cleanup | Verify test builds and scratch coverage, remove only confirmed disposable results. Keep ongoing status until broad journeys are exercised. |
No shared file edits. Hub controls build slots, desktop and deployment. Use separate numbered follow-ups for product repairs. Record concrete limitations and native versus simulated evidence.
Hub owns src/editor/editor.h for a friend declaration only. LibraryDownloadTests supplies a pending request inside the test so real clicks cannot initiate network activity. Check request routing and cancellation.
Hub also corrects malformed round headings in 1639 and 1642 through 1649 fragments reported by changelog.py check. No edits to shared history.

## Desktop mouse evidence
Run GalleryMouse1653 used installed Full 1.2.7. Hub > New Project > Game > Desktop > Raster > Create and open. Project root C:/bdwork/GalleryMouse1653. Text entry only for names and paths. No application commands in the workflow.
- Window > Live Link > Stop > Preview Bridge Changes > Unity Project > VRCDecal1649 returned the existing local package reference. Pairing and transfer remain unverified. The prior VRChat window reported a timeout.
- GameObject > Blockout > Room (Hemisphere) created a parent and an editable child. Dragging the lower divider reproduced the Free overlay problem at two heights. See 1654.
- Shading > Textures > New > Architecture > Bricks. Scrolled Rows and dragged 8 to 16, changed preview, Undo restored 8. Assign to Selection warned on piece and applied on parent. The deselected dome showed the brick pattern.
- File > Save As > GalleryDome. Shading > Lighting > Add Reflection Probe > Generate Lighting produced one 512-pixel map. Inspector showed a 128-pixel capture. File > Save As > DomeBaked updated the lighting path and retained the atlas. New folder contains LightingData.bin, Lightmap-0.hdr, LightmapDir-0.hdr, ReflectionLinks.bin and ReflectionProbes.bin.
- Earlier automation, recorded separately under local-build/verification/audit1650, never counts as desktop interaction. Continue scene reopening, targeted destination setup, all remaining UI journeys and local VRChat testing. No public upload.
- Open Scene > DomeBaked showed 7 objects, the brick material and one 512-pixel map. Selected parent > GameObject > Decal > test.png using the native picker > clicked the dome. Wrapped mesh had 38 faces. Freeze > Project to UV showed non-default material coordinates and requested approval. Approved the wrapped fallback, deselected and saw both graphics on the dome. File > Save cleared the dirty indicator. Unity was disconnected at inspection. This is not a UV bake or a transfer result.
- Joined Windows acceptance recorded in local-build/verification/audit1650. Each variant passed 175 focused checks. Both installed smoke launches passed. Backup local-build/rollback/20261231-113650.


## Desktop follow-up 1671
With a fresh profile, Hub > Crash Reports > Limits showed 30 days and 32 MiB with no reports. No settings changed. Native folder picker focus could not be established reliably, so opened the saved UVFloor1660 scratch scene directly by file. Windows Full 79F10393 at 1602 by 932, mouse except text and Enter for panel creation.
- Hiding Decal test.001 via Visible removed only the UV graphic from the floor. Undo restored it. Hiding Decal test left the floor unchanged and lowered the count from 5466 to 5428 triangles. Undo restored the spherical decal. Did not save the hidden states to Unity.
- Window > My Tools > + created Gallery. Right-click GameObject > 3D Object > Cube > Add to My Tools > Gallery, then Create Cube added exactly one cube. Window > Avatar > Fix Model was unavailable without a rig. Undo removed the cube.
- Window > Board > Boards > New Paper Here added white paper. Double-clicking opened Draw. Window > Layers > New Layer produced two rows. Selected the lower row and added a mask, confirmed [mask] appeared. Eye was clicked but opacity change on blank paper remains visually unverified.
- First-run optional renderer falsely reported a WSL path warning as CPU type. See 1671 for correction. These interactions do not verify all tools or assistive technologies.

### Mouse1696 / Arcade, installed Windows Full
- Selected the Utah Teapot in Hierarchy. Animation Preview at frame 30 moved Y to 0.572 and Curves showed the green key. Turning Preview off restored Y to 0. The title retained an unsaved star, tracked in 1696.
- UV Unwrapping > Smart UV Project > Pack Islands and Stretch produced 58 islands from 32 on 2048 faces. Island mode selected 356 corners.
- Component > Mesh > ArrayModifier tripled the faces to 6144. Inspector > Add Modifier > Triangulate showed 12096 faces. File > Save recorded Count 3 and TriangulateModifier after ArrayModifier on object 4 (SampleScene.scene lines 6698-6741). Disabling the obstructing Blockout revealed all three copies moving in Preview. Undo restored the Blockout.
- File > Projects and Recovery showed only the isolated Arcade path and no timed copies yet. Recovery from an actual backup remains to be exercised.
- The Full 1696 scratch harness passed 87 checks in *recovery96.log (0835, 0903, 0860), including the interval, invalid storage and restoring the earlier revision to a separate path. Simulated elapsed time, no manual restore of a timed desktop backup.
