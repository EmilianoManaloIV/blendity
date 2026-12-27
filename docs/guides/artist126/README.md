# Blendity 1.2.6 candidate guide

Use a disposable room and destination project copies for this rehearsal. Record the candidate revision, editor build, bridge version, destination version and renderer before starting. The [1.2.5 Live Link guide](../live-link-125.md) describes the released baseline.

## Migrate on copies

1. Save and close the source and destination editors. Keep a closed backup of the complete source project, each destination project and their external dependencies. Retain the previous editor and matching bridge packages. Record the original entry scenes and hash the source textures and saved project files.
2. Make separate working copies. Keep settings, generated files, saved lighting and external resources with their associated scenes. Make sure external references in the working copy resolve to copies or to read-only originals. Open the older version offline first and check the room, existing local edits and material assignments. See [opening and copying projects](../projects.md#start-or-reopen-a-project).
3. Open the working copy with the candidate. Choose your destination under **Window > Live Link > Preview Bridge Changes**. Review the versions and paths. If a required dependency or backup is missing, the path points to an original, or a conversion would remove required data such as alpha, cancel or close the prompt. Choose a separate output and a format that preserves the required data before trying again.
4. Blender installation targets the detected application. Copying a `.blend` file leaves the extension shared. Use a disposable virtual machine with an isolated Blender installation and user profile for this rehearsal. Otherwise skip Blender installation and mark the route unverified.
5. In the isolated installer rehearsal, apply only the matching candidate bridge to the disposable destination. Keep unrelated projects closed. Compare the first sync with the copies opened offline, then save and reopen the updated copies. Compare the untouched original file hashes with the baseline. Reopen a fresh copy of the originals offline with the previous version.

## Office Ceiling rehearsal

Use the synthetic Office Ceiling room produced by the room fixture when available in the joined checkout. From the repository root, run `python -B tools/artist126/room/a126_room_fixture.py prepare NEW_DIRECTORY`, then run the same command with `verify` in place of `prepare`. Use a fresh directory. Keep the generated inputs for comparison and edit a copy. The fixture's expected pixels describe the source samples.

In the generated room, Office Ceiling is already assigned. On the editable copy, temporarily give the ceiling a flat material, capture that control, then reassign Office Ceiling. Compare the ceiling and wall images by folder because both are named `albedo.png`. For the cancellation step, use a separate disposable RGBA texture with a transparent corner. Request a JPEG copy and stop before conversion if there is no warning. Record a missing warning as a failed check.

To build a room by hand for a walkthrough, use separate floor, wall and ceiling faces with distinct materials and a separate staircase with collision. Give two wall faces the same texture. Include a destination-only object with a local material. Use a rectangular ceiling image with four distinct corners and an off-centre stripe. Keep the camera, exposure, display transform and frame size fixed. Include a moved-light capture.

| Action | Observe in the destination |
| --- | --- |
| Assign Office Ceiling only to the ceiling. Watch the preview finish, then save and reopen. | The final pattern stays on the same faces and keeps its scale and orientation. The floor, shared wall texture and local material remain as they were. |
| Drag a wall during a large texture upload. | Note the first visible edit and the final revision. Compare final shape, slots, UVs and collision with the clean import. |
| Reassign the ceiling and Undo before the bake finishes. | Check that a late result leaves the material from the last edit in place. |
| Delete the linked staircase in Blendity. | Check that the linked staircase, its helpers, volumes and collision disappear together. Inspect retired generated asset references and verify that local edits and shared assets remain available. |
| Switch to an older branch in a disposable repository. | Check that Live Link pauses, shows the additions, edits and removals, and waits for the artist to sync. Confirm the destination is intact before syncing. |
| Cancel a proposed conversion that would discard transparency. | Close the prompt without applying it. Rerun the fixture verification against the untouched inputs. Reopen the older project offline and compare the texture hashes, alpha, material assignments and saved scene with the baseline. |

Repeat with each destination alone and then with all four connected. Include one slow receiver and reconnect each one individually. Save, close the sender, reopen each destination offline and compare with a clean import. A manually assembled room can exercise the steps. Use the shared fixture for evidence that must compare across runs.

## Destination compatibility checks

| Destination | Native inspection | Renderer and fallback to exercise | 1.2.6 status |
| --- | --- | --- | --- |
| [Unity](../../../bridges/unity/README.md) | Stable asset GUIDs and overrides, submesh triangles, UV and UV2, lightmap index and scale, triggers and LODs. | Built-in, URP, HDRP and a disposable VRChat project. Check compatible, absent and mismatched Light Volumes packages. Exercise a local bake or live lighting where appropriate. | Unverified |
| [Unreal](../../../bridges/unreal/README.md) | Actor identity, material sections, UV sets, collision, trigger groups, reflection captures and saved Content references. | Static and dynamic lighting. Exercise recapture or local rebuild where supported and save, then reopen the level. | Unverified |
| [Godot](../../../bridges/godot/README.md) | Node ownership, surface slots, normals, UV and UV2, collision shapes and saved resource references. | Forward+, Mobile and Compatibility. Check probe placement and exercise local GI or live lights where available. | Unverified |
| [Blender](../../../bridges/blender/README.md) | Collections, instances, corner UV layers, materials, linked data users and packed or external files. | Cycles and EEVEE. Inspect which data can be edited natively, which arrives as metadata and what needs a local render or bake. | Unverified |

Use [the 1.2.5 guide](../live-link-125.md) for baseline fallback steps. Rerun the chosen route on the candidate. Record the status per version, renderer and route. A supported route needs matching native and rendered evidence on the frozen revision, including offline reopening where the output is meant to persist. Mark missing or stale evidence **Unverified**. Record blocked, failed and unsupported cases with their reason.

## Diagnose an update

- If the room is missing, check that **Window > Live Link** is running and that the destination is connected to the intended scene. Check the bridge's version, Auto Connect and any manual port override. To retry one destination, use its **Disconnect** and **Connect** controls while the matching working copy is open.
- If only the look is wrong, compare the face slots, UV orientation, texture dimensions and alpha against the source. Check whether the destination is showing a preview or has the final revision. For stale lighting, compare the bake's geometry and UV2 with the current mesh and pay attention to missing packages and local overrides. Keep the last working copy and record the available local fallback.
- In the Console, `livelink status` reports sender activity. Use **Compare captures** in Live Link, then **Copy JSON report** or the Console command `livelink compare report`. Check that each slot has an actual capture. An empty queue or successful connection leaves the rendered result unverified.
- Keep the expected and observed scene revisions, receiver version, renderer, warning, native object and asset details, source hashes and matching source and destination images. At the same camera, exposure and frame size, compare the ceiling pattern and face boundaries against both the reference and a flat control. Inspect the wall and floor, seams and shadows, and repeat after moving the light. Keep only disposable project data in evidence bundles.

### Keep a Unity mesh after an interruption

Open **Window > Blendity Live Link** in Unity with the correct project and scene connected. Leave **Expire after** off while investigating a missing mesh. If enabled, cleanup can permanently delete eligible recovery copies once the displayed period has elapsed. **Recheck unused Unity meshes** runs cleanup and can move eligible meshes into Recovery. Match the object number and level of detail (LOD) before choosing an action.

- **Keep original mesh** leaves the unchanged mesh in place and protects it from future paired writes. This option can appear when Unity cannot confirm that removing the original is safe.
- If the original is missing, use **Restore mesh** when offered to recover it from the saved copy. If Unity reports a conflict, leave the files in place and check the scene references before trying again.

Keeping a mesh leaves your expiry setting unchanged. To enable expiry, select **Expire after** for the displayed retention period and confirm **Enable**.

## Cancel and roll back

Cancel unsafe conversions before accepting a replacement. If the operation was interrupted or a package or saved file changed before cancellation, disconnect and close both editors. Keep the failed working copy for diagnosis. Restore a fresh copy of the pre-upgrade project, settings, external dependencies and generated data together, then reopen offline with the previous editor and bridge.

Restore destination files as a matching set. For Unity include `Assets` and its metadata, `Packages` and `ProjectSettings`. For Unreal include the plugin, project descriptor, config, Content and saved levels. For Godot include the add-on, `project.godot`, scenes and resources. For Blender use the previous extension and the backup `.blend` with its external or packed images. Check the selected project paths and reopen offline before reconnecting. Compare the saved room, local edits, source texture hashes and lighting with the baseline. Restore external writes from the backup.

## Learn copy

Use in **Assets, Scenes and Files**. The action opens **Window > Live Link**.

```text
# Live Link: check Office Ceiling
Work on copies of both projects. Assign the patterned Office Ceiling image only to the ceiling. Check the final pattern and nearby walls, then save and reopen the destination offline.
! window:Live Link | Open Live Link
? The conversion would remove transparency. What do you do? | Cancel and choose a format that preserves it. Check the source copy before reconnecting.
```

## Candidate release notes

The following changes are planned for 1.2.6. Confirm each on the frozen revision before presenting it as available.

- Live Link aims to show texture and mesh previews while editing and preserve exact final geometry, UVs and assignments. Planned artist controls include per-texture quality overrides, consent for lossy format changes, adaptive performance profiles and automatic baking for incompatible materials by default.
- New projects are intended to start with Protected Sync for destination deletions. The proposed default retention for unused generated assets in Recovery is seven days. Check the Restore and Unlink paths, and verify shared assets and local modifications before describing cleanup.
- Hybrid lighting and Smart Automatic bake timing are the planned defaults. Verify each renderer, compatible package, local bake and fallback before listing support.
- Branch changes are intended to pause Live Link until the artist reviews the differences and chooses to sync. Use **Inspector > Add Component > Auto Colliders** to open setup on an eligible mesh. In **Advanced Preview**, saved compounds offer **Collision updates**. Choose **Adaptive**, **Continuous** or **Manual**. For Manual, choose **Regenerate** and then **Apply Pending Parts**.

Confirm exact control labels, defaults, supported versions, renderer routes and performance against matching native, rendered and recovery evidence. Record limitations with their verified fallbacks.
