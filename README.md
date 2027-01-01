# Blendity

**Blender's modeling, UVs, materials, rendering, rigging and animation, driven like Unity.** Blendity is a free 3D
editor written in C++17. Its windows, navigation, shortcuts, Inspector and Play mode follow the Unity editor;
underneath, its meshes, Edit Mode tools, UV unwrapping, Principled materials, renderers, skins and IK follow Blender's
design and source code. A built-in **Learn** tab teaches each part with short interactive lessons.

![The Blendity editor: a Blockout room with a double door, a grid window and an arched window](docs/images/editor.png)

| Gaussian splats in the Scene view | Sculpt Mode |
|---|---|
| ![A cloud of 100,000 Gaussian splats, imported from a PLY file, in the Scene view](docs/images/splats.png) | ![A sphere sculpted with brushes in Sculpt Mode](docs/images/sculpt.png) |

![A path-traced render: a metal teapot, a glass sphere and a glowing ring](docs/images/rendered.png)

*These example scenes were created with Blendity console commands.*

## Download

**Blendity 1.2.7** · [What changed](CHANGELOG.md#blendity-127) · [User Guide (PDF)](docs/Blendity-User-Guide.pdf) · [Architecture and Engineering (PDF)](docs/Blendity-Architecture.pdf)

Blendity is free. You don't need Blender or anything else: the installer brings everything it uses.

| Your computer | Download |
|---|---|
| Windows 10 or 11 | **[Download for Windows](https://github.com/EmilianoManaloIV/blendity/releases/latest/download/Blendity-Setup-Windows.exe)** |
| Mac with an Apple chip (M1 or newer) | **[Download for Mac](https://github.com/EmilianoManaloIV/blendity/releases/latest/download/Blendity-macos.dmg)** |
| Linux (Ubuntu 22.04 or newer, Fedora, Mint...) | **[Download for Linux](https://github.com/EmilianoManaloIV/blendity/releases/latest/download/Blendity-linux-x86_64.AppImage)** |

Step-by-step install help for each system (including the "Windows protected your PC" and macOS first-run messages) is
in **[docs/INSTALL.md](docs/INSTALL.md)**. Every version is on the
[Releases](https://github.com/EmilianoManaloIV/blendity/releases) page. Macs with an Intel processor aren't supported.
Windows and macOS packages use versioned destinations so you can keep the previous editor installed.

## Start a project in 1.2.7

1. Open the **Hub** and create a project, open a recent one or choose **Migrate to 1.2.7** for an older project. Keep the original until you have checked the migrated scene.
2. Build a room with [Blockouts](docs/guides/blockout-architecture.md). Add a doorway and stairs. Select pieces in the same Blockout and press **Ctrl+J** to preview a join. Check the opening before you apply it.
3. Choose **GameObject > Decal...** or **Textures > New > Decal from Assets**. Choose **Wrapped Mesh** for a sign across tiled walls. Choose **Project to UV** for an editable texture layer on a mesh with unique UVs.
4. For a game scene, preview [Auto Colliders](docs/guides/auto-colliders.md) and check the doorway and stair landings. Pair [Live Link](docs/LIVELINK.md) with the destination project, then save the scene to send edits. Check materials and lighting in the destination.

**Building a VRChat world?** Use a compatible Light Volumes shader on moving objects. After baking in Blendity, save the scene and inspect the lighting in Unity. For a local test, use **Build & Test** in the VRChat SDK. A working volume in the scene does not establish that an animation or an AudioLink signal drives it.

## What you can do

<details>
<summary>Browse the editor tools, workflows and engine integrations</summary>


- **Block out** rooms and buildings: Blockout pieces that add to or cut one mesh, rooms, styled doors and windows,
  preview checked live and baked rooms as volume groups and apply the sensor members in one Undo (round 1035),
  editable joins with bounding box or volume pivots,
  save-triggered Unity mesh updates,
  join selected pieces under their original Blockout and preview repairs for older joins,
  stairs, arches, columns and cut spheres with open or closed rims; SketchUp-style drawing and Push/Pull.
  Start with a domed ceiling or observatory and edit the radius, height, rim and aperture in the Inspector.
  Draw Piece shows Free, Blockout and Editor at the bottom of the Scene view. Each project remembers its choice and starts in Blockout.
  The Draw Piece underline shows the saved placement mode as soon as you release the button.
  Compatible edits on a converted room follow resizes. Review conflicts before replacing the mesh.
  - **[Reference Board](docs/guides/drawing.md)** displays images and existing paper files.
  Narrow docks adapt to the actions in the current tab. Local material search stays available beside the [online catalog](docs/guides/online-materials.md).
  Window > Board and Reference & Planning keep images beside the Scene view.
  [Adjust stair returns, columns, frames and room shells](docs/guides/blockout-architecture.md) directly in the Scene.
  pick individual baked rooms by floor and combine them into named volume groups across meshes (round 1032).
  In Draw Piece, use Blockout for architectural edges and corners, Free for unsnapped placement or Editor for the grid and mesh targets. Hold Ctrl to temporarily skip snapping.
  Choose Free, Blockout or Editor snapping in the Scene while adjusting a new piece.
  - Existing scene sketches are preserved when you save.
  Offset Face moves a flat cap along its normal while keeping tapered walls on their planes.
  Isolated referenced mesh boxes can keep authored side UVs and corner paint on the Field path.
  Bend individual Blockout pieces along a path with the Curve modifier.
  Preview a region from a point inside an edited or imported mesh with axis-aligned rectangular walls (round 1031).
  Keep Volume Group boxes and hulls in place through Bake, Unbake and Join.
  Choose Free, Blockout or Editor snapping while drawing or editing a Blockout.
  Convert a Blockout to an editable mesh and switch back to the original to adjust its properties.
  Combine selected Blockouts as a Compound to move them together and keep editing each room independently.
  Combine Blockout solids by Boolean union with Manifold and keep the originals as hidden backups.
  Preview shared box-room walls and choose which to keep, consolidate, open or connect with a doorway or arch.
  Project decals onto flat, uneven, cylindrical and spherical surfaces (round 1637).
  Disable a styled opening and restore its edited leaves, frames and glass when you enable it again.
  Add doors and windows side by side on the first wall of a box room with the Modeling Tools buttons.
  Switch a linked decal to UV Texture without leaving its previous wrapped graphic visible in Unity.
  Open menus keep their choices visible when the pointer rests on a dropdown arrow.
  Select UV islands without adding a transform to Undo, and use numeric Move inside the UV Editor.
  Scene, Game and Profiler distinguish geometry submissions from measured raster counts.
  Start a Blockout stack with Array to repeat the room with its door leaves and window fittings.
  Press Escape to leave idle Sculpt even after clicking Undo in the status bar.
  The field path can refine its grid to preserve a narrow strip of wall between nearby rectangular openings.
  Unity Live Link uses the native Standard opaque tag when recording material ownership.
  Keep a planar or conforming decal attached to a moving surface as its mesh deforms (round 1643).
  Switch between surface and radial projection in the Inspector while keeping the marked side (round 1668).
  Preview Auto Colliders across objects, filter failed fits and compare the selected cost with the full ready set.
  Volume Groups blend effects across adjoining axis-aligned boxes without fading at shared doorways (round 1018).
  Use Volume Groups > Manage to group picked regions across objects, split a group or merge groups while keeping the target settings (round 1021).
  Open Volume Groups in the Inspector to browse triggers and edit their profiles.
  [Fit L stairs, porticos and pergolas](docs/guides/blockout-architecture.md) with Scene handles and numeric controls.
- **Model** with Blender's Edit Mode tools (extrude, inset, bevel, loop cut, knife), a modifier stack, and
  **sculpt** with brushes, DynaMesh and Dyntopo.
  In Face mode, pick a triangle and choose **Select Surface** to include the entire connected flat patch. Material slots, UV seams and internal edges stay intact.
  Select the flat top of a boss or the floor of a pocket and use **Delete and Heal** to restore the surrounding plane. Choose one convex face with a single ring of perpendicular quad walls on a closed mesh.
  In **N-gon Mode**, click a flat face or box its dot. Use **Mesh > UV > Mark Sharp + Seam** to harden and cut the visible edges together, or **Clear Sharp + Seam** to remove both marks.
  **Modeling Tools** suggests actions for the current selection. Add a command to **Quick Favorites** to keep it visible when the selection changes.
  Search the **Command Palette** by name, modeling synonym or a current shortcut. Unavailable commands explain what to select or which mode to enter.
  On two-core systems, heavy automatic overlap checks after large edits wait briefly for the geometry to settle (round 669).
  [Find Inspector properties](docs/tasks/0851-inspector-fields.md#using-the-inspector), reset fields and enter local lengths or angles.
  Search Add Component for the Physics Door preset or Auto Colliders setup.
  Review compatible objects before adding components or copying modifiers to a mixed selection, then confirm or cancel.
  [Review recent actions and jobs](docs/tasks/0853-console-actions.md#using-console-actions) in Console.
  Long Scene warnings wrap around the overlays. Click the message to read the full entry in Console.
  [Read Blockout dimensions](docs/tasks/0855-modeling-handles.md#using-the-handles) before dragging and choose between overlapping handles.
  [Check render and bake status](docs/tasks/0859-render-status.md#reading-results) and compare CPU and GPU bake work.
  [Review scene destinations and model files](docs/guides/projects.md#check-a-destination) before replacing them.
  Double-click **Blendity.project** or a project scene to open it. For a loose scene, use **Recovery** to locate the project.
  [Switch panels in My Tools](docs/tasks/0862-customization.md#using-my-tools) even in a narrow window.
  [Choose a model export](docs/guides/projects.md#choosing-a-model-export) and check its scale, material files and animation limits.
  [Preview automatic colliders](docs/tasks/0871-compound-colliders.md#using-auto-colliders) on a static mesh before using them in Jolt Play.
  Select Blockout pieces or their folders and choose **Select Blockout Results** in Auto Colliders to preview complete meshes together.
  Choose Advanced Preview to inspect pending collision parts and set per-part materials, layers and triggers (round 956).
  Volume Groups keep one visit per actor across overlapping members and emit a single exit on departure (round 1015).
  [Check a glowing panel](docs/guides/lighting.md#checking-a-glowing-panel) against a neutral floor in Preview Lighting.
  [Arrange lights with modifiers](docs/guides/lighting.md#arrange-lights-with-modifiers) in rows, rings or along a path.
  [Set up room probes and mirrors](docs/guides/lighting.md#reflections) and check the cost in each view.
  Compare [Auto Collider profiles](docs/tasks/0947-profiles.md#choosing-a-profile) by part count and maximum error.
  Blockout door leaves can opt in to Physics Door, and collider previews and applied wires have separate visibility controls (round 1231).
  Select Overlaps in Face Mode switches to Vertex Mode and selects the reported endpoints (round 675).
  Undo after Duplicate or Delete restores the previous object selection and active object (round 884).
- **Unwrap and texture**: a UV Editor, Principled and toon materials, layered procedural textures, painting on the
  model, face-corner paint that survives mesh editing, and texture baking.
  - **Export preferences** compare inherited and requested settings with the encoded texture or lightmap and let you restore inheritance for one field at a time.
  Place an image as a wrapped mesh or project it into a texture with the Decal tools (round 1641).
  Textures cards follow paint Undo and Redo (round 639).
  [Six procedural finishes](docs/guides/procedural-finishes.md) add editable brick, tile, fabric and stone patterns under Textures > New.
  [Quick and Compact UV packing](docs/guides/uv-packing.md) preserve orientation or try several row widths.
  Recreated materials can be assigned at the original path immediately after they are saved (round 671).
  Use Assets > Refresh after restoring or replacing a native material. Save a copy to retain local edits if the file changed outside Blendity.
  [Online materials](docs/guides/online-materials.md) in Window > Materials lets you preview and download CC0 textures from ambientCG into your project.
  Materials and Textures identify [Slot 0 before assignment](docs/guides/online-materials.md).
  [Choose a material provider](docs/guides/online-materials.md) for credited Poly Haven materials or source-checked Wikimedia PNGs through Openverse.
  Preview available thumbnails and open Source Page to check the original before downloading.
- **Light and render**: a realtime rasterizer and a path tracer on the CPU or a Vulkan graphics card, baked
  lightmaps and probes, Gaussian splats (PLY, SPZ, glTF).
  Auto Generate waits one second after lighting edits settle and respects cancellation (round 1078).
  The export preset preview compares texture and lightmap limits for desktop, standalone VR and mobile (round 1492).
  On Windows, Blendity recognizes MoonRay in WSL even when WSL warns about unavailable Windows paths (round 1671).
  Unity Live Link supports baked lights on meshes and their repeated placements, including cleanup after a source light is removed (round 1677).
  The console reports unavailable camera view transforms and keeps the current view (round 657).
  Volume profiles can layer temporary grading, bloom and vignette over camera filters (round 1036).
  Develop the Last Render opens Editing and keeps the edits and history when the pixels match the current render (round 1694).
  Vulkan device creation supports the advertised portability subset (round 616).
  On Vulkan, mesh storage can be reused without disrupting baked lighting on other objects.
  The built-in CPU ray tracer uses less memory when preparing large splat clouds (round 629).
  The Lighting window shows the active update mode first and reveals the full bake counts on hover.
  Bake counts sit directly below the mode so they stay visible in short panes (round 1359).
  Selecting Low releases oversized shadow planes in CPU viewports (round 631).
  CPU viewport shadows reuse stationary depth while a moving caster stays within the same fitted bucket (round 672).
  Find and apply Low, Medium or High Viewport Quality from the command palette.
  Scroll through every matching command and check what Unwrap needs before running it.
  The World HDRI picker can use a generated UV Grid or Color Grid to light the scene.
  A procedural texture selected for the World updates its sky and lighting when the texture changes.
  The physical Sky world's Sun Elevation and Sun Rotation position its sun when there is no enabled Directional Light.
- **Rig and animate**: bones, IK, automatic weights, a dopesheet and curves, a Sequencer, walk cycles, spring bones.
- **Audio zones** blend project-local ambience around the active listener, with bus levels, fades and optional reverb.
- **Inspect Auto Colliders** in the Scene view with collision wires and labeled observations (round 954).
- **Save Volume Groups** with their profiles and overrides. Duplicating a hierarchy gives the copied members separate identities (round 1014).
- **Trace Volume Groups** in Play and scrub an analytic path to inspect overlap without running gameplay actions (round 1025).
Fit closed rectangular slopes, roof panels and ramps with rotated boxes (round 1232).
Choose ramp, tread, hybrid or mesh collision for stairs and preserve flat landings (round 1233).
Choose Adaptive, Continuous or Manual collision timing for an existing collider (round 1234).
  The Stairs preset allows 0.20 m of missed distance and 0.005 m of excess distance (round 1357).
- **Edit Auto Colliders** by part, lock a shape, split a box or join matching neighbors. Mark protected openings and excluded faces (round 955).
- **Work with other tools**: import and export OBJ, FBX, glTF, STL, PLY and USD; Unity packages and scenes, VRM and
  MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  Unreal can keep baked volume groups in a map and deliver visits and weights to locally bound Blueprint handlers (round 1045).
  [Offline volume companions](docs/guides/volume-manifest.md) let you preview object and profile matches before binding a transferred scene.
  Inspect each application's connections in Window > Live Link. Reconnect All restarts the listener for every bridge.
  The Live Link monitor supports per-session transfer statistics and a read-only generated storage preview (round 1087).
  Incoming Live Link review keeps unchecked properties local in a negotiated editing session (round 1088).
  Live Link's Compare captures panel shows matched views, masked heat and a JSON report when supplied with completed captures (round 1090).
  The Godot addon provides a linear lightmap inspection material and preflight for staged LightmapGI bakes.
  Blender pauses Live Link updates until Object Mode and keeps each scene's mirror separate.
  Blender Live Link reports assumed light units and keeps unsupported probes as metadata.
  Use Preview Bridge Changes in Live Link to inspect a project before installing its bridge (round 1129).
  Live Link lists support for extended operations per bridge (round 1159).
  Texture transfer selects a format and resolution for the destination, with compatible alternatives for unsupported choices (round 1169).
  Live Link keeps distinct source material identities when identical-looking materials change slots.
  Material fallback offers automatic UV baking, an approval prompt or an editable native approximation (round 1183).
  Live Link tracks owned objects, helpers, levels of detail, colliders and volumes by stable IDs for source deletion (round 1190).
  Protected Sync lets you restore a deleted copy or unlink it in one destination (round 1191).
  Projects can also ask before deleting the source or restore a missing copy automatically (round 1192).
  Live Link offers project and per-object lighting policies and a bake timing selector.
  Use Texture copy below a material map to set Live Link resolution, format and compression for that texture (round 1265).
  Choose a deletion policy and Recovery retention period per project in the Live Link window.
  In the material Inspector, choose Auto Bake, Ask or Closest Native for unsupported Live Link effects.
  Add reflection probes from Lighting. Live Link shares probe placements and compatible bakes according to project and object lighting settings.
  For paired project sync, enable identity on a saved scene, start Live Link, then use **Enable Pairing and Copy Code**. Paste the code into the destination project and reconnect. Restart and pair again after changing the deletion mode.
  If a Live Link snapshot is deferred, check the log for the affected owner. Repair its material slots or geometry to retry automatically.
  Godot Live Link keeps unused material slots available for later geometry without applying them to unrelated surfaces.
  Unity keeps authored material names across Live Link surface updates.
  In two-way sync, review a destination removal in Live Link. Choose **Keep Source** or select just the named childless object and choose **Confirm Delete Source**. Manage generated files in the destination.
  Paired Unity scenes can recover unused generated meshes in the Live Link window.
  Automatic engine references can be filtered by layer, collection, prefab and visibility where supported (round 1485).
  Engine references keep the same scene object when their source moves or changes mesh. Live Link provides filters and recovery for confirmed deletions (round 1486).
  Deleted engine references have a seven-day recovery window by default. Projects can change the window, keep missing references or review removals first (round 1489).
  In Texture copy, choose Shared or a target platform to override individual Live Link texture settings. Use Reload Profiles in Live Link after changing Hub profiles in another window.
  Paired Blender placements can share a mesh, freeze their geometry or unlink from updates (round 1502).
  Paired Blender previews can receive JPEG and floating-point EXR texture copies (round 1506).
  The Hub previews bridge versions and project changes before installation while sync stays off (round 1527).
  Live Link loads Hub texture profiles before the first scene save (round 1664).
  glTF and GLB exports approximate Glass and Frosted Glass with alpha blending.
  Godot Live Link can replace static compound collision with native shapes and overlap areas. Configure matching layers and physics materials in the Godot project.
  Unity Live Link translates roughness into smoothness for Standard, URP Lit and HDRP Lit and keeps local shader assignments.
  Godot keeps the previous linked scene while receiving a replacement snapshot (round 1107).
  Godot Live Link preserves supplied lightmap UVs and tangent signs on linked meshes (round 1108).
  Godot's surface translator supports packed maps and per-instance cutouts. Live delivery depends on negotiated material support (round 1109).
  In Godot games, bind Volume Groups to local camera, weather, water, audio, hazard, navigation and scene resources (round 1114).
  The Blender adapter can prepare scoped return proposals for review. Live delivery requires a compatible return channel.
  Live Link retries a refused static asset once. Edit the geometry, apply the preset again or reconnect to try again (round 1321).
  Live Link lets you request Freeze Copy, Resume Following or Unlink Copy Permanently for the selected mesh (round 1477).
  Paired Unity Live Link can share one managed mesh across explicitly linked static placements at each level of detail (round 1499).
  Paired Godot placements with the same managed source share a static mesh per detail level (round 1501).
  The Godot dock reports paired PNG dimensions and transfer size or explains why it kept a local texture (round 1505).
  Unreal Live Link accepts static Auto Collider sets with per-owner channel and trigger settings (round 964).
  [Transfer collision shapes](docs/guides/collider-transfer.md) with Live Link or named mesh exports.
  Live Link queues volume groups for compatible bridges after their collider updates and shows pending groups (round 1041).
  Unreal Live Link previews volume groups and bakes them to persistent level actors (round 1044).
  Unity pauses imports during Play and reconnects on return. Its Live Link window shows the active render pipeline and session.
  Unity Live Link can preview imported SH on a matching baked probe layout and request a separate realtime reflection capture (round 1094).
  Unreal Live Link reconnects on level changes and checks for unsaved work before baking volumes (round 1099).
  Unreal Live Link previews linked PBR maps, emission and alpha on transient material instances (round 1101).
  Unreal Live Link previews calibrated lights and reflection boxes. Check the Output Log for assumed units and missing sky assets. Rebuild reflections locally (round 1102).
  Unreal can check staged rooms for CPU Lightmass and preview imported RGB atlases separately (round 1103).
  Unreal editor capture previews use the selected camera pose and an explicit lens and crop (round 1104).
  Pin approved profiles on baked Unreal volume groups to route weighted Blueprint events and suspend queries when a cell unloads (round 1106).
  Live Link can prioritize the active mesh between background map chunks for each negotiated receiver.
  Live Link preview rates and memory budgets adapt under Balanced, Maximum, Efficient and Custom profiles.
  Choose Simplified, Last Accurate or Full geometry for complex objects.
  Live Link can display a lightweight texture before the selected-quality map arrives.
  Unity Live Link checks for duplicate object IDs and generated mesh references before reconnecting (round 1204).
  Unity receives linked Light Probe Groups and offers imported SH preview for matching Unity probe layouts (round 1205).
  Unreal Live Link keeps mesh material sections and both transmitted UV channels and preserves local children when linked actors are removed (round 1206).
  Live Link keeps engine references and their generated trigger boxes local to Blendity (round 1487).
  Unreal Live Link updates shared transient mesh previews while leaving baked packages independent (round 1500).
  Unreal Live Link identifies preview lighting and reports the dimensions and estimated base-level memory of paired texture copies (round 1504).
  Unreal Live Link queues native box reflection captures and preserves saved material slots across mesh LODs (round 1207).
  Unreal mesh previews retain authored UVs and saved mesh copies preserve the material assignments of each supplied LOD (round 1282).
  For paired Unreal Live Link, put the saved workspace pairing code alone on the first line of `Saved/BlendityPair126.txt` in the Unreal project before connecting. Add `automatic` on a second line only to allow the sender's automatic restore mode. Otherwise use **Restore all missing paired previews** or **Unlink all missing paired previews** in Live Link. Two-way mode preserves the source. Reopen the level before changing pairing. Saved baked copies remain separate.
  With catalog126, Unreal stores private mesh descriptions under Saved/Blendity126 in a 32 MiB catalog with Meshes and Recovery/Meshes sections. Source Undo restores a retired copy on the next complete inventory. To allow permanent expiry on later inventories, put the exact pairing code alone in Saved/BlendityExpire126.txt. Remove that file to stop expiry. The source project sets retention, default seven days. In two-way mode, remove one linked preview and use **Request source deletion** twice, then confirm separately in Blendity. Reconnect after declining. Restore and Unlink remain available before requesting deletion. Saved Content packages stay separate.
  Blender keeps compound collider data as metadata only (round 0965).
  Blender Python can inspect saved Volume Group bounds and preview a locally bound camera exposure (round 1122).
  Blender checks lightmap UVs before replacing an atlas preview or starting a local bake (round 1438).
  Unity saves linked meshes under `Assets/Blendity Live Link/Meshes/`.
  Live Link tracks evaluated meshes per scene object, including shared instances and unique copies.
  On save, Live Link sends position changes or a replacement mesh when the layout changes.
  Save after Undo or Redo to publish the result. Reconnection uses the last eligible save.
  Linked asset migration previews type folders and resolves occupied names before a native receiver moves assets (round 1189).
  Supported receivers can move confirmed unused generated assets to Recovery after a complete sync (round 1193).
  Blender stages exact mesh and UV updates and preserves shared mesh data.
  Blender preserves local slots on shared meshes after reopen.
  Blender can pair a separate mirror with one project, branch and scene.
  Paired Blender projects keep replaced mesh data available for recovery inside the blend file.
  Live Link keeps mirrored UV seams consistent when reusing a static mesh (round 1407).
  If cleanup is blocked after packaging, choose **Keep original mesh** to protect the unchanged Unity mesh from future paired writes.
  Live Link preserves the direction of baked VRChat Light Volumes in Unity (round 1700).
  Restore verified assets with their references intact, and set how long each project keeps them in Recovery (round 1194).
  Unity Live Link receives static Auto Collider parts with triggers, physics materials and layer masks.
  Unity Volume Groups support local UnityEvents, AudioSource levels and optional rendering Volume weights (round 1043).
  Prepare Local Volume Adapters pins Unity room effects to local targets and lets game code query the winning room (round 1098).
  Unity Live Link adds VRChat components only when selected (round 1490).
  Unity Live Link applies completed Blendity lightmaps from `Assets/Blendity Live Link/Lightmaps/`.
  The Live Link bake inspector explains skipped objects and asks before replacing authored lighting.
  For incompatible lighting, disconnect and use Tools/Blendity/Bake Lighting in Scene Copy in Unity.
  Live Link keeps surface and baked lightmap coordinates separate and writes split tangents for normal mapping.
  Unity Live Link can receive authored Light Probe Group positions and compatible L2 samples (round 1199).
  Live Link can send a Reflection Probe's box and compatible native cube, and signal when the destination needs a recapture (round 1200).
  Unity Live Link verifies a VRChat Light Volume's source bake and requires compatible package support before sending it (round 1201).
  [Rehearse a 1.2.6 Live Link upgrade on copies](docs/guides/artist126/README.md) and check Office Ceiling, cancellation and rollback (round 1254).
  Unity keeps exact atlas UV2 coordinates when a page changes and both lightmap formats arrive.
  Live Link preserves the baked triangle diagonals when sending linked meshes and reusable geometry (round 1322).
  Unity matches Live Link assets to lightmapped meshes even when the source has no texture coordinates.
  After Unity refuses a lightmap update, restore the edited lighting or geometry and retry without losing local material overrides.
  Unity Live Link batches project ownership checks before writing lightmap UVs (round 1658).
  Transfer VRC Light Volumes to a saved Unity scene and use a compatible material to shade moving objects. Live Link queues atlas packing after each changed bake (round 1699).
  Invited peers can edit shared scenes and notes with recoverable local revisions.
  Participant-specific replicas can withhold hidden objects and shared geometry.
  A shared Scrum board tracks assignments, sprints and linked scenes.
  Project Git tracks staged and working files and exposes whole-file conflict versions.
  Project settings support individual object, material and texture overrides. Repository and workspace choices are local.
  Branch checkout pauses Live Link until the reloaded project's changes are reviewed and approved for sync.
  Version Control compares asset and scene previews side by side (round 1223).
  Setup, Project Git and GitHub share the selected repository and discard late status replies.
  A verified GitHub profile supplies missing commit author fields without changing Git settings.
  Stage or unstage the project, selected folders or individual files (round 1518).
  Scene selections identify related hierarchy, geometry and material changes for review.
  Review component dependencies before staging selected edits from a saved scene.
  The Project Hub opens on Projects. Press F6 to move between the section list and the current page, then Tab to reach an action.
  Select project folders, files or saved scene components and review dependencies before staging (round 1530).
  The Changes panel groups assets and previews the commit count as files are excluded (round 1224).
  Version Control compares local and incoming asset conflicts and can preserve both versions (round 1225).
  The branch picker shows upstream status, recent branches and favorites alongside local and remote branch search.
  Preview affected files before confirming branch creation, a checkout, or a local fast-forward merge.
  Version Control pages commit history with branch labels, authors and merge ancestry.
  Review staged paths and the author before committing locally. Confirm the account and branch separately to push or retry.
  [Project folders and recovery](docs/guides/projects.md) keep the active scene with its assets and offer ten-minute recovery copies.
  The Hub separates project recovery, mesh history and deleted references and previews recovery destinations.
  [Blendity Hub](docs/guides/projects.md) lists pinned projects, recent folders, available updates and release notes.
  Undo the last saved Settings choice or review a bridge replacement before applying it.
  New projects can start with Studio, Game or Mobile settings and a choice of target platform and renderer.
  Each project can remember its preferred editor and ask before switching versions.
  Loose scene recovery shows matching projects and missing assets before you choose Locate, Import or New Project (round 1473).
  Search Projects by name or path, mark favorites and use saved scene layouts to recognize recent projects.
  Choose a template, target and renderer in New Project. Installations shows editor versions and optional libraries and offers a backup before upgrading.
  Hub and Window > Crash Reports share local crash history and let you copy a report.
  Modeling Tools shows the current Join shortcut in its tooltip.
  The window and door lessons can start a room in a separate Blockout.
  GitHub project operations support HTTPS cloning, private repository creation and draft pull requests.
  Project Git distinguishes local branches from cached origin branches and can create a local tracking branch.
  Open browser sign-in, switch GitHub CLI accounts and remember a preferred login per repository.
  Version Control History shows commit subjects and any available author and date details (round 1355).
  Browser sign-in uses GitHub CLI to copy a one-time code for the GitHub device page (round 1516).
  The Hub can sign in through the browser, clone a project, switch branches on a fresh clone and show cached sync status.
  Browse the active account's repositories, check visibility and access, and review a clone or private repository creation from Version Control.
  Refresh recent GitHub account activity and inspect pull request reviews, changes and checks in Version Control.
  Shared projects support private join links, nearby passcode rooms, optional HTTPS rendezvous and a host-set participant limit.
  Open Window > Network to host, discover and join sessions on the same LAN and see connected peers.
  - **Steam Workshop**: [import installed characters and maps](docs/guides/workshop.md) from loose files or VPKs.
  Pose classic SFM characters with their bones and materials.
  Import classic BSP maps with terrain, brush models and placed props.
  Half-Life: Alyx and CS2 characters retain supported skins, materials and textures.
  Immediate Unity reimport reuses metadata checks after verifying the current asset index (round 673).
  Their compiled maps bring in world geometry and placed props.

The full list, stage by stage, is in **[docs/FEATURES.md](docs/FEATURES.md)**.

</details>

## Your first minute

1. Install and open Blendity. In **Projects**, choose an existing project or create one to start editing.
2. Press **F1** for the **Learn** tab, or pick a stage from the **Layout** dropdown (top right).
   The shortcut shown beside **Help > Learn Blendity** opens help for the focused control or current task. During a Blockout resize, release the handle or cancel to see the full lesson.
   Try [Auto Colliders](docs/guides/auto-colliders.md) on a crate, two rooms and stairs.
3. **Alt+drag** orbits, the **wheel** zooms, **W / E / R** move, rotate and scale, **Tab** enters Edit Mode,
   **Ctrl+P** plays, and **Ctrl+K** finds any command by name.
   Use **Window > History** to check where Undo applies. Image edits and scene changes have separate histories.
   In a short History panel, scroll to reach the image buttons and scene steps (round 1695).
   Switch rotation and scale shortcuts under **Edit > Blender Transform Keys**, or revisit the keyboard presets under **Help > Welcome**.
   Press and release **Alt** by itself to focus the menu bar. Alt chords preserve the current keyboard focus.
   In Lighting or with a material selected in Materials, choose **Customize** to pin, hide or move actions in this workspace. **Restore defaults** resets the current panel.
4. In Preferences, press **Tab** or **Shift+Tab** to move between controls. The field you are editing stays in view when settings change the layout.
5. Under **Guidance and spacing**, try **Brief tooltips**, **Status hints**, **Viewport labels** and **Roomier rows**. **Reset Guidance** restores just these four defaults.
   Switch an artist panel between Simple and Advanced to change the available actions. Important warnings and recovery actions stay visible.
   Use Customize to pin, hide or reorder a workspace panel's controls. Restore defaults resets that panel.
   Hover or focus a compact action for help. Show details opens its explanation in the panel.
   Use F6 and Tab to reach artist panel actions. Focused actions display their full label and help.

## Learn more

- **[The manual](docs/MANUAL.md)** - the work stage by stage, with examples.
- **The Learn tab** (F1) - interactive lessons with Try-it buttons.
- **Hub Settings and Learn** let you choose project defaults and read tutorials offline.
- **Animation and Sequencer** show the frame above the tracks. Hover there to check the clip or sequence before editing.
  Scroll below the Sequencer toolbar to reach all tracks and triggers in a short dock.
  Scrub in Animation Preview without marking the scene as changed (round 1696).
  Scrub in Sequencer Preview while Live Link sends the last saved pose (round 1697).
  Use double quotes around clip names with spaces in Sequencer commands (round 1698).
- [Motion Library](docs/guides/motion-library.md) — Find an original walk or a wave, review local motion packets and open Mixamo in your browser.
- [Motion Library](docs/guides/motion-library.md) — Preview on a neutral or selected skeleton, check mapping and save to a separate clip.
- [Motion Library](docs/guides/motion-library.md) — Use Motion Layer in Sequencer to add an upper-body gesture to a walk, fade it and bake a separate clip before IK.
- **Version Control** — inspect and commit project changes, resolve scene conflicts, and review GitHub pull requests in a dockable panel. [Guide](docs/guides/version-control.md)
  Artist commits preview eligible changes and honor staged selections.
Repository setup previews the project's `.gitignore`, and History shows branch and merge edges with selectable commit details.
- **The books** (PDF, attached to every release): [User Guide](https://github.com/EmilianoManaloIV/blendity/releases/latest/download/Blendity-User-Guide.pdf) and
  [Architecture and Engineering](https://github.com/EmilianoManaloIV/blendity/releases/latest/download/Blendity-Architecture.pdf), each ending with the full reference list.
- **For developers:** [ARCHITECTURE.md](docs/ARCHITECTURE.md), [decisions/](docs/decisions/) (ADRs),
  [PERFORMANCE.md](docs/PERFORMANCE.md), [USABILITY.md](docs/USABILITY.md), [requirements.md](docs/requirements.md)
  and [AGENTS.md](AGENTS.md) (engineering standards and handoff).
- **Known limits and what changed** in each version: [CHANGELOG.md](CHANGELOG.md).

## Build from source

You only need a compiler; the small libraries Blendity copies from Blender are in `extern/`.

```bash
build.bat release all            # Windows: finds Visual Studio / Build Tools automatically
```
```bash
./build.sh release all           # Linux (g++ + libx11-dev) and macOS (Xcode command line tools)
```

Blender's prebuilt libraries (faster rendering, denoising, video export), CMake and the other options are in
**[docs/BUILDING.md](docs/BUILDING.md)**.

<!-- Refresh the linked test results at release. -->
GitHub Actions tests Windows, Linux and macOS. The [1.2.7 Linux run](https://github.com/EmilianoManaloIV/blendity/actions/runs/53102232643/job/164438982645)
passed 1,115,539 checks across 6,196 tests.

## License

Source: **GPL-2.0-or-later**, the same as Blender (`LICENSE`). **Binaries are distributed under GPL-3.0-or-later**,
because they include libraries under other compatible licences; the details are in
[licenses/README.md](licenses/README.md) and the people and projects Blendity follows are named in
[CREDITS.md](CREDITS.md). Your scenes, meshes, textures and renders are yours.

Anthropic's Claude Code helped build Blendity through 1.0.0. Development continues with OpenAI Codex under the owner's direction and review. The program
itself runs no AI except an optional, local download. See [docs/AI_DISCLOSURE.md](docs/AI_DISCLOSURE.md).
[Privacy and network access](docs/PRIVACY.md) explains update checks, peer connections and GitHub transfers.

## Engine and editing notes

<details>
<summary>Display capture, bridge settings and advanced workflows</summary>

### Unity display capture

In Unity use the Camera component menu **Blendity Capture Display PNG** for a 1920 by 1080 frame and adjacent observation JSON. Select a new file. Verify timing, exposure and output settings before comparing. Use **Restore Scene Lighting** on Blendity Look to return to local lighting. Clear **Preserve Local Look** and resync to resume.
For diagnostics call `RenderProfiles.CaptureLinear(camera, absolutePngPath, width, height)` in a fresh scratch folder with Unity 6 URP. Use a single HDR game camera, Linear project, native scale, no MSAA, active renderer features or post processing. The adjacent `.linear.rgb` holds top-left RGB float32 little-endian pixels. Check the hashes and both passes in `.linear.json`. Unity time alone cannot verify playback alignment.

- Unreal Live Link can copy a selected mesh preview into a saved static asset. See tools/ll125/tests/1100/README.md for the command, material requirements and offline checks.

Unreal can propose selected generated actor changes when the connected host supplies edit bindings (round 1105).

- Godot Live Link preserves local surface overrides by source slot when empty slots disappear and return. See bridges/godot/README.md.

- Godot Live Link places native light probes and keeps local LightmapGI data. See bridges/godot/README.md.

- For optional Godot project pairing, local removal choices and supported preview formats, see bridges/godot/README.md.

- Godot Live Link applies material updates by source slot even when earlier slots have no faces.

In Unreal, [Bake Scene Assets and Disconnect](bridges/unreal/README.md#bake-a-linked-scene-1313) writes new assets for the linked scene. Save the level to keep the actors.

- See bridges/godot/README.md for paired Recovery settings and the two-way removal prompt.

Choose GameObject > Decal... and choose a transparent wrapped mesh or an editable UV layer.

In a UV decal's Inspector, review the affected surfaces and approve a wrapped fallback, pause placement or skip incompatible surfaces.

Place an image with a click or Enter, choose a UV compatibility policy per decal and review a wrapped fallback before applying it.

UV decals tolerate tiny rounding differences on shared corners. Planar projectors skip distant triangles.

Preferences keeps the Libraries download option visible on narrow screens. Confirmation buttons stack at larger display scales.

In Textures, select the Blockout parent to apply a texture to Slot 0. Edit individual piece materials in the Inspector.

File > Open Recent includes successful Save As destinations.

Open Recent distinguishes scenes with the same name and shows their paths on hover.

UV decal previews refresh when a layer is baked or removed.

Decal Advanced offers custom texture dimensions and power-of-two resolution presets.

After a backup interruption, Live Link retries outstanding transfers against the last saved scene.

Wrapped decals follow the surface shading across smooth curves and sharp edges.

Wrapped decals stay visible while the Inspector updates their projection.

</details>
