# Blendity 1.2.6 Live Link guide

Try the upgrade on copies of a small room and its destination projects. Start with one destination and check the saved result offline before connecting others. For a 1.2.5 project, check the [1.2.5 Live Link guide](../live-link-125.md).

## Migrate on copies

1. Save and close the source and destination editors. Keep a closed backup of the complete source project, each destination project and their external dependencies. Retain the previous editor and matching bridge packages. Record the original entry scenes and hash the source textures and saved project files.
2. Make separate working copies. Keep settings, generated files, saved lighting and external resources with their associated scenes. Make sure external references in the working copy resolve to copies or to read-only originals. Open the older version offline first and check the room, existing local edits and material assignments. See [opening and copying projects](../projects.md#start-or-reopen-a-project).
3. Keep destination editors closed. Open the working copy with Blendity 1.2.6. In **Window > Live Link**, choose **Stop** if the sender is running. Choose your destination under **Window > Live Link > Preview Bridge Changes**. Review the versions and paths. If a required dependency or backup is missing, the path points to an original, or a conversion would remove required data such as alpha, cancel or close the prompt. Choose a separate output and a format that preserves the required data before trying again.
4. Blender installation targets the detected application. Copying a `.blend` file leaves the extension shared. Use a disposable virtual machine with an isolated Blender installation and user profile for this trial. Otherwise skip Blender installation.
5. Install the matching 1.2.6 bridge in the isolated test environment. Open the destination copy while the sender is stopped. Keep unrelated projects closed.
6. **Before connecting Unity**, back up the saved scene and its lighting. Check **Window > Blendity Live Link > Override Unity Lightmaps**. Leave it off to protect existing assignments. With it enabled, an incoming bake, including on reconnect, can detach Unity baked lighting from the whole scene, including unlinked objects. Turning it off stops future overrides and does not restore previous lighting.
7. In Blendity, choose **Start** under **Window > Live Link**. Compare the first sync with the copies opened offline, then save and reopen the updated copies. Compare the untouched original file hashes with the baseline. Reopen a fresh copy of the originals offline with the previous version.

## Office Ceiling rehearsal

To try the example from the root of a source checkout, run `python -B tools/artist126/room/a126_room_fixture.py prepare NEW_DIRECTORY`, then run the same command with `verify` in place of `prepare`. Use a fresh directory. Keep the generated inputs for comparison and edit a copy.

In the generated room, Office Ceiling is already assigned. On the editable copy, temporarily give the ceiling a flat material, capture that control, then reassign Office Ceiling. Compare the ceiling and wall images by folder because both are named `albedo.png`. For the cancellation step, use a separate disposable RGBA texture with a transparent corner. Request a JPEG copy and stop before conversion if there is no warning. Choose a format that preserves transparency.

To build a room by hand for a walkthrough, use separate floor, wall and ceiling faces with distinct materials and a separate staircase with collision. Give two wall faces the same texture. Include a destination-only object with a local material. Use a rectangular ceiling image with four distinct corners and an off-centre stripe. Keep the camera, exposure, display transform and frame size fixed. Include a moved-light capture.

Use the checks below on disposable copies. If a control is unavailable or the result differs, stop syncing and keep the last working copy. The [room trial results](#what-the-room-tests-showed) cover only some of these checks.

| Action | Observe in the destination |
| --- | --- |
| Assign Office Ceiling only to the ceiling. Watch the preview finish, then save and reopen. | The final pattern stays on the same faces and keeps its scale and orientation. The floor, shared wall texture and local material remain as they were. |
| Drag a wall during a large texture upload. | Wait for the final revision. Compare final shape, slots, UVs and collision with the clean import. |
| Reassign the ceiling and Undo before the bake finishes. | Check that a late result leaves the material from the last edit in place. |
| Delete the linked staircase in Blendity. | Check that the linked staircase, its helpers, volumes and collision disappear together. Inspect retired generated asset references and verify that local edits and shared assets remain available. |
| Switch to an older branch in a disposable repository. | Check that Live Link pauses, shows the additions, edits and removals, and waits for the artist to sync. Confirm the destination is intact before syncing. |
| Cancel a proposed conversion that would discard transparency. | Close the prompt without applying it. Rerun the fixture verification against the untouched inputs. Reopen the older project offline and compare the texture hashes, alpha, material assignments and saved scene with the baseline. |

Repeat with each destination alone and then with all four connected. Include one slow receiver and reconnect each one individually. Save, close the sender, reopen each destination offline and compare with a clean import.

## Choose a lighting fallback

Keep local lighting when a transfer fails. Check material UVs against the texture separately from the non-overlapping UV2 needed for baked lighting. See the [first sync and bake walkthrough](../live-link-125.md) for detailed steps.

| Destination | Check after sync | If the bake fails |
| --- | --- | --- |
| [Unity](../../../bridges/unity/README.md) | Check mesh GUIDs, submesh faces, material overrides, UV2 and lightmap assignments in your pipeline (Built-in, URP or HDRP). For VRChat, check for absent or mismatched Light Volumes packages. Preserve local material edits outside generated objects. | For HDRP or a rejected page, disconnect and use **Tools > Blendity > Bake Lighting in Scene Copy** with eligible meshes. Otherwise keep lights live. |
| [Unreal](../../../bridges/unreal/README.md) | Check actor identity, material sections, collision and saved meshes in Content. | Keep transient actors live. For stale reflections, try a local recapture or rebuild. For a local Lightmass build, use a saved Static Mesh with valid lightmap UVs in a separate map. |
| [Godot](../../../bridges/godot/README.md) | Check node ownership, surface slots and saved resources after reopening. | Use live lights for Mobile or Compatibility. In Forward+, try local GI with LightmapGI only with persistent meshes and valid UV2. |
| [Blender](../../../bridges/blender/README.md) | Check the linked collection, corner UVs and packed or external images. Treat collision metadata as a reference. | Use an EEVEE live view. For a Cycles bake, disconnect and duplicate the mesh and material as independent data outside the linked collection. Save or pack the image. |

## What the room tests showed

The trials used Unity 2022.3.22f1, Unreal 5.8.4, Godot 4.7.2-stable and Blender 5.2.2 LTS. Each used a dedicated test sender. These trials covered one room fixture. They leave collider removal, renderer and package compatibility, matched renders, paired recovery and the installed GUI unverified.

- **3559** used 1.2.5 bridge handshakes. Independent review confirmed that all four destinations received a ceiling texture change and a stair deletion. Each reconnected separately. Saved scenes reopened offline and matched a fresh import for the checked room data.
- **901f** used 1.2.6 bridges and a dedicated sender linked from that revision’s Full build objects. All four automated observation checks passed. Manual review is pending.
- **e9ae** used 1.2.6 bridge archives and a dedicated sender built from e9ae source with the 901f Full build objects. The Unreal plugin included extra test instrumentation. All four automated observation checks passed. Independent review confirmed the first room trial only. The changed ceiling and unchanged walls persisted across individual reconnects, save, offline reopen and fresh import. Each destination removed the editable stair and kept the baked stair.

Unity and Blender bridge code changed after e9ae. Check your saved scene again with the bridge version you intend to use.

Godot intermittently reported textures still allocated at shutdown. In e9ae, the live editor reported four and the clean import reported two. The cause is unknown.

## Diagnose an update

- If the room is missing, check that **Window > Live Link** is running and that the destination is connected to the intended scene. Check the bridge's version, Auto Connect and any manual port override. To retry one destination, use its **Disconnect** and **Connect** controls while the matching working copy is open.
- If only the look is wrong, compare the face slots, UV orientation, texture dimensions and alpha against the source. Check whether the destination is showing a preview or has the final revision. For stale lighting, compare the bake's geometry and UV2 with the current mesh and pay attention to missing packages and local overrides. Keep the last working copy and use the local fallback above.
- In the Console, `livelink status` reports sender activity. Use **Compare captures** in Live Link, then **Copy JSON report** or the Console command `livelink compare report`. Check that each slot has an actual capture. An empty queue or successful connection leaves the rendered result unverified.
- Record the expected and observed scene revisions, receiver version, renderer and source hashes. At the same camera, exposure and frame size, compare the ceiling pattern and face boundaries against both the source image and a flat control. Inspect the wall and floor, seams and shadows, and repeat after moving the light.

### Keep a Unity mesh after an interruption

Open **Window > Blendity Live Link** in Unity with the correct project and scene connected. Leave **Expire after** off while investigating a missing mesh. If enabled, cleanup can permanently delete eligible recovery copies once the displayed period has elapsed. **Recheck unused Unity meshes** runs cleanup and can move eligible meshes into Recovery. Match the object number and level of detail (LOD) before choosing an action.

- **Keep original mesh** leaves the unchanged mesh in place and protects it from future paired writes. This option can appear when Unity cannot confirm that removing the original is safe.
- If the original is missing, use **Restore mesh** when offered to recover it from the saved copy. If Unity reports a conflict, leave the files in place and check the scene references before trying again.

Keeping a mesh leaves the recovery copy and expiry setting unchanged. **Recovery retention (days)** in Blendity sets the period. To enable expiry, select **Expire after** for the displayed retention period and confirm **Enable**.

## Cancel and roll back

Cancel unsafe conversions before accepting a replacement. If the operation was interrupted or a package or saved file changed before cancellation, disconnect and close both editors. Keep the failed working copy for diagnosis. Restore a fresh copy of the pre-upgrade project, settings, external dependencies and generated data together, then reopen offline with the previous editor and bridge.

Restore destination files as a matching set. For Unity include `Assets` and its metadata, `Packages` and `ProjectSettings`. For Unreal include the plugin, project descriptor, config, Content and saved levels. For Godot include the add-on, `project.godot`, scenes and resources. For Blender use the previous extension and the backup `.blend` with its external or packed images. Check the selected project paths and reopen offline before reconnecting. Compare the saved room, local edits, source texture hashes and lighting with the baseline. Restore external writes from the backup.

## Learn copy

In **Learn**, open **Assets, Scenes and Files** and find this lesson.

```text
# Live Link: check Office Ceiling
Work on copies of both projects. Assign the patterned Office Ceiling image only to the ceiling. Check the final pattern and nearby walls, then save and reopen the destination offline.
! window:Live Link | Open Live Link
? The conversion would remove transparency. What do you do? | Cancel and choose a format that preserves it. Check the source copy before reconnecting.
```

## Check collision after a mesh edit

Outside Play and Edit Mode, select the mesh. If setup is hidden, choose **Inspector > Add Component > Auto Colliders**. In **Advanced Preview**, a fresh setup offers **Automatic refit preview**. For a Basic fit, return to **Preview Colliders**. For a saved advanced compound, set **Collision updates** to **Adaptive**, **Continuous** or **Manual**. For Manual, choose **Regenerate** and then **Apply Pending Parts**. Check the fit in Play and test contacts in the destination. See [Auto Colliders](../auto-colliders.md).
