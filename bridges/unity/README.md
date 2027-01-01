# Blendity Live Link for Unity

[First sync, lighting presets, recovery and downgrade](../../docs/guides/live-link-125.md#unity)

A Unity Editor package that keeps GameObjects in the open scene in step with the scene open in Blendity, as you work
(task 0174; the protocol is [docs/LIVELINK.md](../../docs/LIVELINK.md)). One way: Blendity is the source.

## Install

In Blendity, open **Window > Live Link > Preview Bridge Changes** and choose the destination
to inspect versions and file changes before installing. To check the connection afterwards,
enter `livelink peer unity` in the Blendity console. Verify a lamp move in the destination.
**Reconnect all** interrupts the other bridges too.

Unity 2022.3 LTS or newer.

- **From Blendity:** Window > Live Link > Install a Bridge > Unity Project..., and pick the project's folder: the package
  goes into its `Packages` folder (an embedded package Unity loads when the project opens).
- **By hand:** `python tools/package_bridges.py` makes `com.blendity.livelink-<version>.tgz` (Package Manager > + > Add
  package from tarball) and `BlendityLiveLink-<version>.unitypackage` (Assets > Import Package > Custom Package); or
  Add package from disk with `bridges/unity/com.blendity.livelink/package.json`. Every file has its `.meta`
  (`tools/unity_meta.py`), as an immutable package needs.

## Find your mesh files

Connect Live Link and look in **Assets > Blendity Live Link > Meshes** in Unity's Project window.
Each linked mesh gets a Unity `.asset` file named by object ID and level of detail (LOD 0 is the main mesh).
Static meshes, skinned meshes and meshes with blend shapes use the same folder. Save the scene to keep
the links across restarts. Reconnecting updates those files in place.

Live vertex changes save after half a second of inactivity, on scene save or on disconnect.
Duplicate a mesh asset if you want a frozen copy. Removing a linked object or LOD leaves its files
in the project. Moving a file outside the mesh folder makes the next full update create a new file.

## Bring in baked lighting

With Live Link 1.2.0 or later connected, turn on **Contribute GI** for a mesh in Blendity, then use
**Generate Lighting** in the Lighting window. Unity applies the finished bake automatically.
Find the HDR texture assets in **Assets > Blendity Live Link > Lightmaps**. The corresponding
mesh assets carry the baked charts in UV2. Save the Unity scene to keep these links on reopen.

Rebaking creates files for changed pixels and reuses identical pages. Old files stay available to
other scenes. Moving or changing an object in Blendity drops its stale lightmap. Generate Lighting
again to update it. Clearing baked lighting in Blendity removes the linked assignments.

This transfers the colour pages of a completed Blendity bake to matching static base meshes.
Use pages up to 2048 x 2048 and a Unity scene with no bake or non-directional lightmaps.
A directional Unity bake or another lightmap on the same renderer takes precedence.

For automatic replacement, open **Window > Blendity Live Link** and enable **Override Unity
Lightmaps**. This defaults to off and is stored locally for the saved scene in this project.
Open only that scene, exit Play mode and finish any Unity bake first. Enabling the option
does not change existing lighting until a valid Blendity bake arrives. Reconnecting can
also send the current bake. Live Link updates linked mesh UV2 and lightmap assignments.
Unity lighting data or directional maps can require detaching baked lighting for the
whole scene, including unlinked objects. Keep a backup or use the scene copy command first.
Unity lighting files remain on disk. Save the scene to keep the import. Turning the toggle
off protects future Unity assignments and does not undo an import.

To work in a separate copy, disconnect Live Link, save the scene and close any additive scenes.
Choose **Tools > Blendity > Use Blendity Lighting in Scene Copy** in Built-in or URP.
The new scene drops Unity baked lighting for all objects, including unlinked ones. Existing
linked lights resume following Blendity. Reconnect, check the applied page in the Console
and save the copy. Its linked meshes acquire separate asset IDs on sync. The source scene
and its Unity lighting assets remain available. Local light edits are protected. After
changing a light, regenerate lighting in Blendity to update baked pixels.

The bridge refuses an occupied page filename if its contents differ. Move that file and reconnect.

For a linked light whose direct contribution is in the bake, the editor uses Unity's
[Mixed Subtractive mode](https://docs.unity3d.com/2022.3/Documentation/Manual/LightMode-Mixed-Subtractive.html).
The linked light stays enabled for dynamic receivers. Unity uses the page on static lightmapped surfaces.
Use the Built-in pipeline or URP with a shader that supports this mode. Keep independently baked
receivers that need realtime light from the same sun in a separate scene. Unity applies the mixed
mode to the whole light, including its interaction with other lightmapped surfaces.
The bridge leaves native bake results on existing lights alone. Clearing the last assignment
restores the previous output of each affected linked light. HDRP direct-light pages are skipped.

Preview lighting, skins, lower LODs, directional data and shadow masks are outside this transfer.
The editor restores links on scene open. Player builds and shader-specific appearance need separate checks.

## Use

Nothing to do: with Auto Connect on (Window > Blendity Live Link; on by default) it connects whenever Blendity's Live
Link runs - Blendity starts it with itself and writes `~/.blendity/livelink.json` saying where - and after Blendity
closes or restarts it waits for it again. Disconnect holds it off until Connect; a port overrides the file's.

The objects appear under a GameObject "Blendity Live Link" in the open scene. Each carries a `BlendityLink` with its
Blendity id; nothing else in the scene is touched. Blendity is Unity's own left-handed Y up, so positions, rotations
and scales come across as the same numbers.

| Blendity | Unity |
|---|---|
| objects, hierarchy, transforms | GameObjects with the same parents and local transforms |
| meshes, modifiers applied | Meshes (a submesh per material slot; 32-bit indices past 65,535 vertices) |
| vertices moving (Edit Mode drags, skinning, physics) | the mesh's vertices moved in place, normals worked out again (hard edges stay hard) |
| PBR materials and their maps | URP Lit, or Standard in the built-in pipeline (colours made gamma), opaque, cutout or transparent, culled or double-sided; Base, Normal, Metallic and Emission maps from the pixels Live Link sends (round 377) |
| Toon materials | the same Lit material, and a `BlendityToon` component holding every toon field per slot for your own toon shader |
| lights | Directional, Point, Spot, Rectangle and Disc lights with the same intensity, range and angles (Unity's area lights are baked only: they light nothing until you bake) |
| cameras | Cameras (disabled, so the Game view keeps yours) with the same field of view, clipping and physical lens |
| the look (round 376) | RenderSettings (Trilight ambient, the procedural or panoramic skybox, linear fog); colours made gamma; a Blendity Look object keeping the scene's own lighting (Restore Scene Lighting in its menu); in a URP project a global Volume with ColorAdjustments, Tonemapping, Bloom and Vignette (turn Post Processing on for the camera) |
| armatures and bones | empty GameObjects posed as the bones; a skinned mesh (round 378) is a SkinnedMeshRenderer on them, its keys as blend shapes |
| clips (round 379) | an AnimationClip asset in Assets/Blendity Live Link/Clips (localPosition, localRotation, localScale curves) |
| LODs and colliders (round 380) | an LOD Group (the renderer, then `<name>_LOD<n>` children); Box, Sphere, Capsule and Mesh Colliders |
| The world's components (round 403) | `vrccomponents` carries the Scene Descriptor too (spawns by id, spawn order and orientation, reference camera, respawn height and behaviour, portals, interact layers, gravity, capacity, draw distance) and the Pipeline Manager (blueprint id, content type), set on the SDK's components by reflection. Every native component of rounds 401-403 goes both ways: the scene's look, lights, cameras, reflection probes, the avatar's and the world's components. |
| The avatar's components (round 402) | `vrccomponents`: an object's VRChat components as Blendity holds them - the Avatar Descriptor's every field (view, lip sync, visemes, eye look rotations, eyelids, playable layers by asset path, expressions), each PhysBone (every field, the colliders and ignored transforms by id), PhysBone Collider, Contact Sender / Receiver (tags, receiver type, parameter) and VRC Constraint (kind, weight, sources with offsets, affected axes) - set on the SDK's components by reflection, enums by their names; "none" leaves the object alone. |
| A scene's look and reflection probes (round 401) | the world's fog as Unity's own mode (Linear, Exponential, Exponential Squared) with its density and the reflection intensity; a light's Shadow Type, Shadow Strength and Indirect Multiplier; a Reflection Probe (`reflectionprobe`: mode, box size and offset, box projection, intensity, blend distance, importance, resolution, HDR, clips) as Unity's own component on the object |
| VRChat setup | Ordinary sync applies static flags and leaves VRChat components alone, even on rigs with visemes or spring chains. Add the desired components in Blendity or Unity. Select Pipeline Manager separately when required. An explicit avatar descriptor also needs an Animator, which the bridge adds if missing. Update older bridges before syncing. |

## Test

- In Unity: add `"testables": ["com.blendity.livelink"]` to the project's `Packages/manifest.json` (a package's tests
  show only then), then Window > General > Test Runner > EditMode > `RecordedSessionLeavesTheScene` replays the
  recorded session in the repository (`tests/fixtures/livelink_stream.bin`).
- `ConnectsByItselfAndAppliesTheSession` connects with no port typed: start `py tools/livelink_fake_server.py --dir
  <folder>` first and give Unity the same `BLENDITY_PREFS_DIR=<folder>`; without a fake server it is skipped.
- **Run (2026-10-29, Unity 6000.6.7f1, batch mode):** both pass (`Unity -batchmode -nographics -projectPath <project>
  -runTests -testPlatform EditMode`), the package imports without a warning. The run found two faults, fixed:
  `TryAutoConnect` called while connected dropped the link and started over, and opening another scene left the
  linked objects behind with the old one - the link now starts again in the new scene.
- `LiveSessionTests.FollowsALiveBlendity` follows a running Blendity: Blendity's suite runs it with
  `BLENDITY_TEST_BRIDGE` (see [LIVELINK.md](../../docs/LIVELINK.md#testing-a-bridge-live-round-318)). Run on
  2026-10-29: LIVE OK, the longest editor frame 33.3 ms while a 32,514-vertex mesh deformed. A project made by
  Install a Bridge compiled the package with no error.
- **VRChat's real SDK (round 396):** `py run_sdk_tests.py <Unity.exe> <VCC avatar project> <VCC world project> [--work
  C:/blvrc] [--update]` copies the projects (never touching them), adds the bridge, replays the session and has the SDK
  check the result - the control panel's errors and warnings and the avatar's Performance Rank (PC and Android) - and runs
  `ReplayTests` on the real types. Run on 2026-11-02 (SDK 3.10.6, Unity 2022.3.22f1): both pass, no SDK error; it had
  found an avatar with no body, a missing Animator and pipeline manager, and the link's components refused - all fixed.
  `--update` keeps the avatar's report as `tests/fixtures/vrchat_sdk_avatar.json`, which Blendity's Budget is tested
  against. Uploading stays the user's (it needs their login).
- **VRC Light Volumes (rounds 397-398):** with the package in a world project, the harness's world check also requires
  the session's Light Volume and Point Light Volume made, registered and refreshed, and the hall's bake from Blendity
  saved by the package (its first voxel to 1%, a changed byte refused). Run on 2026-11-02 with Light Volumes 3.0.1: passes.
- Without Unity: `ReplayCheck/ReplayCheck.cs` runs the package's framing, JSON and glTF reading on the same session
  with any C# compiler (its header has the command); `ReplayCheck.exe --live <python> <repository's blendity folder>`
  finds the stand-in Live Link (`tools/livelink_fake_server.py`) through the discovery file twice, as the package does.

## Compound collision

Use **Auto Colliders** on a static mesh in Blendity. Preview the fit and check the opening before applying it. Live Link creates one marked child per part under the linked object. Changing or removing the fit replaces those generated children. Keep hand-authored collision on separate objects. A receiver without compound support can show no collision. Verify the opening and the solid edges in Play Mode.

Large compounds transfer in one message up to 1 MiB per owner. Update both ends before sending more than 64 parts. The convex hull vertex limit remains 64 per hull.

With the v2 Live Link extension, boxes, spheres and Y capsules use native Unity colliders. A convex hull uses a convex MeshCollider. Static owners must have no Rigidbody or ArticulationBody in their parent chain. Avoid shear and use uniform scale for spheres and capsules. A rejected update clears the whole linked set for that owner. Check the Console for the owner ID and reason, correct the input and reconnect to request a fresh snapshot.

- Leave a material key empty for the project default. Otherwise supply a Unity physics material GUID (32 hexadecimal digits), or put a unique asset label such as **BlendityCollider-stone** on the physics material for key **stone**. Label keys allow 1 to 64 ASCII letters, digits, underscores or hyphens. The asset supplies friction, bounce and combine settings.
- Layer numbers map directly to Unity layers. Mask bits exclude unwanted layers on the generated collider. The project collision matrix must allow the requested pairs. The bridge leaves that matrix unchanged. Triggers use **Is Trigger**. For trigger callbacks use a compatible moving body on the other object.
- File import carries geometry only. The Unity export profile writes one named convex mesh per supported part, for example **Door_part_5_Collider**. Use Live Link to transfer native primitives and per-part physics settings.

## Volume Groups

Version 1.2.4 requests vg1 alongside Auto Colliders v2. Older senders can keep
sending their usual objects. Each received group has a **Blendity Volume Group**
component under **Blendity Live Link**. Identify it by the decimal group ID.
A member can reference a trigger part, all triggers on that owner, or a generated
local box or convex trigger. Solids never become triggers. A missing owner,
a mismatched Auto Collider source, an incomplete update or unsupported geometry
leaves the affected group inactive. Check the Console for rejected updates.
Convex point sets are limited to 4–128 vertices and require successful Unity
cooking. Sheared and singular transforms are unsupported.

1. In Edit Mode, wait for sync to finish. On the group component, add local
   **Bindings** with the exact purpose and key of the intended profile.
   Assign local UnityEvent callbacks, an audio source and listener, or a
   compatible rendering Volume and camera as appropriate. Received strings
   cannot install components or select project code. No project settings change.
2. Choose **Window > Blendity Live Link > Persist Volume Groups** to activate
   complete definitions for offline play. Save the scene. Disconnect preserves
   these definitions. Edit Mode previews alone are inactive.
3. A full sync retires previous definitions. After receiving updates, persist
   again and save. The group component retains local bindings and callbacks
   even when a definition is retired. Keep generated holders under their
   original owner. Manual components on a holder survive trigger replacement.

For automation, feed the usual lines through LiveLinkStream and LiveLinkApplier.
After a complete update, check HasVolumePreview and call PersistVolumeGroups()
in Edit Mode before saving. Inspect GetBindingStatus(effectId) on the group for
the local binding state. Play Mode changes are temporary.

### Blockout texture sections

Select sibling Blockouts and use **Mesh → Group Blockouts**. With the section selected, choose **Mesh → Bake Blockout to Mesh**, then **GameObject → Bake Textures…**. Each baked child gets its own texture set. The queue runs one child at a time. Grouping keeps the geometry separate.

Set the texture scale for each material slot on the Blockout parent. Zero inherits the shared scale. More specific piece and face settings take precedence. Live Link carries texture coordinates, tiling and offsets for supported materials. Bake procedural shading to image textures before transfer. Different Unity shaders or lighting can still change the result. Locally replaced materials remain in place.

Update both the editor and the Unity package and resync to hide trigger helper meshes. Removing collision leaves the helper invisible. Ordinary rendered meshes retain their visibility.
