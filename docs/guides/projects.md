# Work in a Blendity project

## Blendity Hub

Launch Blendity without a scene or choose **File > Projects and Recovery**. The Hub appears inside the editor after any first-run prompts. **Continue** returns to the current project. **Open** starts a separate editor for another project. Hover over a shortened path to see the full location.

Use **Pin** to keep a project above recent folders. **Forget** removes only the local bookmark. Reopening that project adds it again. If you moved a folder, choose **Open Project** at the new location and forget the old path. Reopen the Hub to refresh changes from other editors.

The installed version appears beside the latest check result. **Check for Updates** contacts GitHub. **Changelog** opens Version History with release notes for your platform, fetching them if necessary. Unlisted builds have no automatic version comparison. Select a version to read its notes before deciding whether to install it.

## Start or reopen a project

Choose **File > New Project** and pick an empty folder. Blendity starts a separate editor there and offers GitHub setup. The current editor stays open. For an existing project, use **File > Open Project** and select the folder containing Assets. From a terminal, pass the folder with `Blendity --project "<folder>"`.

Choose **File > Save Project** to write the current scene and its edited assets. Blendity gives an untitled, external or recovered scene its own name under `Assets/Scenes`. Use **Save As** to choose a particular name. Other saved scenes remain in the folder. The project remembers the last local scene opened or saved under Assets. An explicit scene at launch takes priority.

Keep the entire folder together when copying it. `Blendity.project` stores the entry scene as a relative path. Models, materials, textures, animation clips, scene files and bake data stay in their usual folders. Save external dependencies inside the project before moving it. Personal editor preferences stay on this computer. A legacy folder with Assets gains the manifest when you save a scene inside Assets.

## Check a destination

If the Hub reports an unavailable entry scene, restore the missing file at the listed location and reopen the project. Blendity leaves the project entry unchanged while you look for it. Opening another local scene or saving a new one under Assets can change that entry.

Hover over a folder in Project to see its full path. If Search hides all results, clear the query. If the folder is missing, use the parent folder or restore it. In the built-in Save As dialog, check the scene path, then choose **Save**. If the file exists, choose **Replace** or **Cancel**.

Import Preview identifies the receiving scene and Assets directory. Hover over the title for the source file. Reimporting can update companion files. In Export, check the suggested path. When the editor asks you to review a destination, **Write Files** permits replacement of matching files, including companion materials, binary data and exported textures. Choose a fresh folder to keep the previous set. **Cancel** leaves those files alone.

## Connect a team

Use **File > Set Up GitHub** to preview the ignore file and repository settings. [Version Control](version-control.md) explains commits, branches, clones and publishing. Review any existing ignore file yourself and include `/.blendity-recovery/`. Use **Window > Network** for a [nearby live session](collaboration.md).

## Recover interrupted edits

For an unsaved local scene, Blendity checks for changes every ten minutes and keeps up to 24 different scene snapshots per project under `.blendity-recovery`. It waits for authoring mode during Play, previews, shared editing and active edits. A pending write never replaces an earlier checkpoint. If the disk is full, check the Console and save manually.

1. Open **File > Projects and Recovery** and choose a timestamp in UTC. Browse older copies if necessary.
2. Save any current work when prompted. Check the recovered scene before proceeding. It opens as an unsaved copy with its captured materials detached from shared files.
3. Choose **Save Project** to keep it separately. Open the earlier scene if you want to compare the two.

Recovery copies contain scene data. Files such as external textures, source models and baked lightmaps still need to be present. Keep a separate backup of the project. A crash before the first checkpoint can lose unsaved work.

See [task 0835](../tasks/0835-project-recovery.md) and [ADR 0182](../decisions/0182-project-recovery.md).

## Choosing a model export

For Godot 4.7.2, choose **GLB or glTF** to preserve metallic and roughness settings. In the [Godot import checks](../perf/0872-supplement.md#model-exchange-in-godot), Godot changed both settings for Copper on FBX and OBJ import. Check the imported materials before using them in a scene.

In Blender 5.2.2, use **-Z Forward** for Y-up OBJ and **Y Forward** for Z-up OBJ. If a glTF rig opens with an offset rest pose, try clearing **Guess Original Bind Pose** and compare a keyed frame. Check metallic values after FBX import. The [interchange fixture](../tasks/0867-model-interchange.md) lost Copper's metallic value in Blender.

Keep a native scene for later edits. In the export options, check **Selected Only**, **Apply Modifiers**, **Scale** and the loss warning. Use a separate folder so companion files stay with the model. Check the file type again if you change the extension.

| Format | What to check at the destination |
| --- | --- |
| OBJ | Static geometry. Keep the MTL and images together. Check the up axis manually in other tools. Blendity recognizes its own Z-up header. Removing the header restores the Y-up assumption. Smoothing on/off can vary per face. Numbered smoothing groups and authored corner normals can change. |
| FBX | Y up. Check materials against the original because the writer uses Phong. Enable Armatures and Animation for a rig. Check texture paths or embed supported images in binary FBX. Object parent links are flattened. |
| GLB / glTF | Y up. Keep the BIN and external images beside a separate glTF file. Enable Keep Transforms for individual pivots. Objects remain at the top level. Shear and mirrored transforms can be baked. Check imported joints, shape keys and clip timing. |
| Text USD | Check the stage up axis. Expect static meshes and simple preview material values. This exporter omits image maps and skeletal animation. A receiving tool can recompute normals. |
| STL / PLY | Use STL for triangles only. PLY also supports selected vertex attributes. Neither carries the editable material graph or a rig. |

For Blender, match **Up Axis** when using OBJ. For Unity, Unreal and Godot the **Colliders** choice names exported meshes for a particular importer. Verify the resulting shapes in the target editor. Mesh names alone cannot guarantee collision behavior. Check that one metre at scale 1 has the expected size, that the model faces the intended direction, and that both sides of each UV seam still use the right image. See [the interchange checks](../tasks/0867-model-interchange.md).
