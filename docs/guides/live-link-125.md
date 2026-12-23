# Live Link 1.2.5 first sync and bake

Allow ten minutes of hands-on time per destination, plus installation, shader compilation and baking. Start with the matching bridge installed on the same computer. Use a copy of a small project. Keep a closed backup of both scenes, project settings, generated assets and the previous bridge version together.

## Minutes 0–2 • Pick a route

Open the [example presets](../../tools/ll125/guides/presets.csv) as a table. Match your current renderer and try the route by hand. These are suggestions for a fresh scene, not a support guarantee. Keep existing destination lighting first. Check the receiver before accepting a fallback. If neither option is available, record the reason and skip that step.

- **Live** means the destination shades with its own lights. No bake is required.
- **Imported** means the destination uses completed Blendity lighting on matching surfaces.
- **Native** means you bake with the destination's tools and save its output.
- **Preview** means a temporary view for inspection. A visible atlas alone proves neither a native bake nor offline persistence.

## Minutes 2–4 • Try the Learn action

In Blendity, open a room with a doorway, a matte wall, a floor and one lamp. Frame the door with a camera. Save a copy. Give a separate object in the destination a local material so you can spot unwanted changes.

In **Learn**, find **Live Link: the scene in Blender or Unity as you work** and choose **Start Live Link and open its window**. You can also use **Window > Live Link** or enter `livelink start` in the console. Open one destination below. Look for the room under **Blendity Live Link**. If empty, check Auto Connect, clear any manual port override and reconnect. Check that both apps use the same account and the port in `~/.blendity/livelink.json`. Keep unrelated projects closed. If your build offers peer selection, try `livelink peer unity` (or `unreal`, `godot`, `blender`). This selects a view. An unknown queue count does not confirm delivery.

Move the lamp sideways. Check that one lamp moved, then undo in Blendity and check it returned. Keep local work outside generated objects. Treat sync as one-way unless you explicitly enable a supported return workflow.

## Minutes 4–7 • Bake the room

Outside Play, select the wall and floor meshes and enable **Contribute GI**. In the Lighting window enable **Baked Global Illumination**, set **Max Lightmap Size** to 1024 (Unity transfer supports up to 2048 × 2048) and choose **Generate Lighting**. If no surfaces qualify, check the mesh flags and remove animation from the test surfaces. Wait for completion. Save the source scene. A source bake exercises the sender even when the destination stays live.

Use only one lighting contribution per lamp on each surface. If a wall doubles in brightness, compare with the preview hidden and check whether direct light is already in the page. Keep the original light for moving objects. Avoid forcing an unsupported direction or shadow mask into a color-only route.

### Unity

Open **Window > Blendity Live Link** and expand the linked GameObject. For Built-in or URP try a scene with no existing bake and a compatible shader. Check the renderer's lightmap assignment, the mesh's second UV channel and **Assets/Blendity Live Link/Lightmaps**. Save the scene. If a directional bake or local assignment blocks transfer, keep it. For HDRP try a separate static scene with native Unity lighting and use Generate Lighting there if eligible. Otherwise keep lights live. See [Unity bake limits](../../bridges/unity/README.md#bring-in-baked-lighting).

To downgrade, restore the prior embedded package under `Packages` or the original package manifest and lockfile for a managed install, together with the matching Assets and metadata. Never clear shared pages to fix one scene.

### Unreal

Open **Window > Blendity Live Link** and inspect the World Outliner folder. Its transient actors have no saved mesh file. Use Lumen for a live view where enabled. Path tracing requires a supported host and produces a render. For static lighting, first verify a durable Static Mesh in the Content Browser with a valid lightmap UV channel. Use a saved static actor in a Lightmass-enabled level, build lighting and save the level and build data. If only transient actors exist, stay live. Baking volumes does not persist the room. See [Unreal setup](../../bridges/unreal/README.md#use).

To downgrade, restore the project's previous Plugins/BlendityLiveLink copy, project descriptor, Content and level data together. Rebuild the plugin for the original engine if needed.

### Godot

Open a 3D scene and the Blendity dock beside the Inspector. Inspect the linked node and save the scene as `res://Room.tscn` in the copy. For Forward+, verify persistent meshes with non-overlapping UV2 and static GI enabled. Add LightmapGI, bake lightmaps and save the data beside the scene, for example `res://Room.lmbake`. Check its assigned data resource in the Inspector. If the mesh vanishes on reopen or UV2 is missing, stop and use live lighting. Start with live lights for Mobile and Compatibility and check on the target device. See [Godot setup](../../bridges/godot/README.md#use).

To downgrade, restore `addons/blendity_livelink`, `project.godot`, the scene and its original resources together. Check the plugin is enabled.

### Blender

Open **3D Viewport > Sidebar (N) > Blendity**. Inspect the linked collection and save a new `.blend`. Start with an EEVEE live view. For a native Cycles bake, disconnect, duplicate the mesh and material as independent data outside the linked collection and work in a separate file. Activate the intended non-overlapping UV map, select an Image Texture node with a new blank image in each material and bake Diffuse with only Direct and Indirect enabled. Save the image from the Image Editor beside the file as `Room.exr` or pack it and save again. A black result warrants checking the lamp, normals and active image. Collider and group metadata do not run gameplay. See [Blender setup](../../bridges/blender/README.md#use).

To downgrade, disable the newer extension, reinstall the previous zip and open the backup with its original external images.

## Minutes 7–9 • Recover a rejected or interrupted update

In the copy, move a contributing wall after baking. Its old page no longer matches. Check that Unity drops the stale assignment. On other receivers check the live geometry separately and treat the old bake as stale. Cancel a test rebake if available. Keep the last saved version until the replacement completes.

If an update is rejected, record the destination, object, warning and last accepted revision. Check for missing pages, changed UV2 or a local override. Keep the override. Correct the source, regenerate lighting for changed geometry, wait for completion and disconnect and reconnect for a full sync. Verify the wall, lamp count, local material and any manual collider. If a return edit conflicts, compare the latest source value before proposing a fresh change. Never replay an old approval.

For an older peer use ordinary scene sync and only advertised features. For rollback, disconnect, close both editors and restore the pre-upgrade copies with the matching sender and bridge using the destination notes above. Reopen offline first. Undo cannot recover overwritten external files.

## Minute 10 • Inspect the evidence

Save a source reference, destination render and absolute difference image together for each attempt. Use matching camera, crop, resolution (try 1920 × 1080), exposure and display transform. In an image editor place the render above the reference in Difference mode at full opacity. Inspect door edges for framing shifts, the matte wall for brightness and the floor for missing shadows. Record renderer, versions, route, skipped features and warnings beside the images. Repeat after the lamp move. Missing images leave the comparison unverified.

If you have a comparison bundle, open the matching scene and renderer folder. For example, inspect `mansion/UnityUrp/Mono/pair.json` alongside the reference and destination Linear and Display files. Check camera pose, frame time, filters and material inventory before judging differences. A blocked pair needs new evidence. A pair marked for review still needs a person to inspect it. For bake evidence, check the bundle manifest for the route, status, warning and fallback. Synthetic controls cannot verify a live render.

Save, close Blendity and reopen the destination. Check the local material and any saved lighting without a sender. Compare UV2 orientation and material roughness with the original wall. Walk through the door in the game and verify disabled triggers remain silent after reconnect. Expect temporary previews to disappear. For games, check a separate offline build before relying on the result for delivery.
