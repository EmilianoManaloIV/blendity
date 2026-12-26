# Blendity Live Link for Godot

[First sync, lighting presets, recovery and downgrade](../../docs/guides/live-link-125.md#godot)

A Godot 4.2+ editor add-on that keeps nodes in the edited scene in step with the scene open in Blendity, as you work
(task 0276; the protocol is [docs/LIVELINK.md](../../docs/LIVELINK.md)). One way: Blendity is the source.

**Status:** tested in Godot 4.7.2 (2026-10-29): both tests below pass headless, and the add-on connected by itself
to a running Blendity through the discovery file and built its sample scene.

## Install

In Blendity, open **Window > Live Link > Preview Bridge Changes** and choose the destination
to inspect versions and file changes before installing. To check the connection afterwards,
enter `livelink peer godot` in the Blendity console. Verify a lamp move in the destination.
**Reconnect all** interrupts the other bridges too.

- **From Blendity:** Window > Live Link > Install a Bridge > Godot Project..., and pick the project's folder: the add-on
  goes into `addons/blendity_livelink` and is enabled in `project.godot`.
- **By hand:** `python tools/package_bridges.py` makes `blendity_livelink-godot-<version>.zip`; unzip it into the
  project (it holds `addons/blendity_livelink`), then Project > Project Settings > Plugins > enable Blendity Live Link.

## Use

Open a 3D scene. With Auto Connect on (the Blendity dock, right, beside the Inspector; on by default) it connects
whenever Blendity's Live Link runs - Blendity starts it with itself and writes `~/.blendity/livelink.json` saying where -
and after Blendity closes or restarts it waits for it again. Disconnect holds it off until Connect; a port overrides
the file's.

The objects appear under a node "Blendity Live Link" of the edited scene, each with its Blendity id as the metadata
`blendity_id`. Godot's axes are glTF's (right-handed, Y up, metres), so the numbers come as Blendity sends them.

| Blendity | Godot |
|---|---|
| objects, hierarchy, transforms | Node3D / MeshInstance3D with the same parents and local transforms |
| meshes, modifiers applied | ArrayMeshes, a surface per material slot |
| vertices moving | the surfaces rebuilt with the moved positions, normals worked out again (hard edges stay hard) |
| PBR materials and every map | StandardMaterial3D (colours made sRGB), opaque, scissor or alpha, culled or double-sided; Base, Normal, Metallic, Roughness and Emission maps from the pixels Live Link sends (round 377) |
| Toon materials | the same StandardMaterial3D, every toon field in its metadata `blendity_toon` |
| lights | DirectionalLight3D, OmniLight3D, SpotLight3D (an area light as an omni) |
| cameras | Camera3D with the same vertical field of view, clipping and orthographic size |
| the look (round 376) | a WorldEnvironment: a procedural, physical or panorama sky, depth fog, tonemap exposure and mode, glow (Bloom) and adjustments (Color Grading), colours made sRGB; no vignette in Godot; a scene's own WorldEnvironment is warned about (Godot draws one) |
| armatures and bones | plain nodes posed as the bones; a skinned mesh (round 378) has a Skeleton3D posed from them and a Skin, its keys as blend shapes |
| clips (round 379) | an Animation in the "blendity" library of an AnimationPlayer ("Blendity Animation") under the animated object |
| LODs and colliders (round 380) | `<name>_LOD<n>` MeshInstance3D children switched by visibility range; a StaticBody3D "Blendity Collider" with the shape |
| VRChat setup (round 381) | not taken (VRChat is Unity's); meshes count for GI by default |

## Test

The folder `bridges/godot` is a tiny project holding the add-on:

    godot --headless --path bridges/godot --script res://smoke_test.gd
    godot --headless --path bridges/godot --script res://auto_connect_test.gd -- <python>

`live_session_test.gd` follows a running Blendity: Blendity's suite runs it with `BLENDITY_TEST_BRIDGE` (see
[LIVELINK.md](../../docs/LIVELINK.md#testing-a-bridge-live-round-318)). Run on 2026-10-29: LIVE OK. The longest poll
was 42.6 ms while a 32,514-vertex mesh deformed, because every surface is rebuilt and its normals worked out again.

Run `godot --headless --path bridges/godot --import` once first. `<python>` is a real interpreter's path: on Windows
the `python` on the PATH may be the Microsoft Store's stub, which starts nothing. Godot 4.4+ writes a `.uid` file
beside each script; they are kept in the repository and the package, and `.godot/` (its cache) is ignored.

`smoke_test.gd` replays the recorded session (`tests/fixtures/livelink_stream.bin`); `auto_connect_test.gd` connects to
`tools/livelink_fake_server.py`, a stand-in Live Link, through the discovery file, and again after it restarts.

## Compound collision

Use **Auto Colliders** on a static mesh in Blendity. Preview the opening, then apply the fit. The bridge creates individual collision shapes under the generated static body. It replaces the set when the fit changes and clears the generated shapes if the fit becomes stale. Keep your own collision shapes separate. Test passage through the opening and contact at each edge in the running scene.

### Negotiated static sets

Updated Live Link peers accept more than 64 parts on a single owner. Each v2 snapshot must fit in one 1 MiB message. Reconnect after updating both ends. Older peers may still restrict the part count.

With a compatible sender, boxes, spheres, Y capsules and convex hulls become native shapes. Solid parts with the same material and filters share a StaticBody3D. Overlap sensors use Area3D. Keep the owner and its ancestors at positive uniform scale. Moving sets, mirrored or sheared bases, nonuniform scale and a material on an area are unsupported. A rejected replacement clears the linked shapes. Correct the reported cause and sync again.

Use the same layer order in both projects. Wire layer 0 is Godot layer 1. Masks use the same 32 bits. Zero disables both scanning and detection. Configure reciprocal filters on interacting objects. Godot can allow contact when only one side scans the other, so asymmetric project filters do not guarantee mutual exclusion.

For keyed solid materials, set the project setting `blendity/physics_materials` to a Dictionary from exact wire keys to PhysicsMaterial resources before connecting. For example, map `stone` to the project's stone physics material. Verify its friction, bounce and combine settings in Godot. Empty keys use engine defaults. Unknown keys reject the whole set.

Run `godot --headless --path bridges/godot --script res://ac123_test.gd` in a scratch checkout. The replay expects warnings for stale geometry, missing material and a scale change. Look for `AC2 failures 0`.

## Volume groups

With the 1.2.4 add-on installed, sync before saving the scene. Each referenced
AC2 trigger keeps its own collision filters. A group can select individual
parts or all triggers from one source revision. Analytic boxes and convex
regions use separate Area3D sensors with reflected X coordinates. Keep the
object hierarchy at positive uniform scale.

The Live Link root stores group settings in `blendity_volume_groups`.
CollisionShape3D nodes store `blendity_volume_members` by stable group ID.
Renaming a linked owner in Godot does not change those IDs. The next object
update can restore its Blendity name. Keep the generated BlendityVolumes
child and the add-on scripts with the saved scene. Put local behavior in
your own scripts and connect to `group_entered` and `group_exited`. Use
`bind_camera(actor, camera, key)` or `bind_audio(actor, bus, key)` on that child
for project-specific overrides. Incoming keys never load project assets.

Disconnect keeps the last committed scene and discards partial transfers.
Sync clears linked memberships before rebuilding them. Missing triggers or a
changed source retire the affected group. Sync again after repairing the source.
Run `godot --headless --path bridges/godot --script res://volume_editor_test.gd`
in a scratch project. Expect one stale-source warning and zero failures.

## Keep local work through a mesh update

Set a surface override on the linked MeshInstance3D using a local material. Save the scene before closing Godot. When the same scene reconnects, the bridge restores the override by Blendity material slot, even when an empty slot temporarily drops out of the mesh. Older saved scenes use surface order until the first updated mesh arrives. Keep the same slot numbers in Blendity to retain those assignments.

A mesh can arrive after the scene hierarchy. Wait for it before checking UVs, tangents or mesh collision. An invalid replacement leaves the last accepted live mesh intact. If the source deletes a linked object, local children move to the Live Link root. Local nodes under a generated physics body stay with that body while the bridge removes its generated shapes.

## Reflection and light probes

Linked reflection boxes become ReflectionProbe nodes that capture the Godot scene once. A compatible sender can also place up to 4,096 native LightmapProbe nodes for each probe group. The bridge uses the current Live Link session and preserves authored order. Godot captures reflections and bakes its own global illumination.

Set `blendity_override` to `true` on a linked probe or its owner to keep your Godot placement through updates and same-scene reconnects. A marked probe protects its entire group from source replacement. If the source removes an owner, local children of its generated probes move under plain nodes in the Live Link root. Check any affected bake paths after the move.

### Check a local LightmapGI bake

The Blendity dock saves its local bake guidance with the scene. After placement changes, save a staging copy and disconnect Live Link or turn off Auto Connect. Keep that copy disconnected until you finish. In an editor with a supported rendering device, use one LightmapGI directly under the staged scene root and verify the stationary meshes have non-overlapping padded UV2 charts. Keep existing native bake data in the original scene.

1. Select the staging copy's LightmapGI in the Scene dock. In the Blendity dock, enter a fresh `res://` `.lmbake` path and confirm **Saved copy and verified static UV2**. Select **Stage bake**.
2. Use **Bake Lightmaps** in the Godot inspector and save the data to the exact staged path. Keep the scene and its contributors fixed while the bake runs.
3. After Godot finishes, select **Check bake** in the Blendity dock. This rejects changes to staged geometry, materials, transforms, lights, probes or LightmapGI settings. It checks the staged resource and its contributor paths on Godot versions exposing native lightmap textures and users. Save and reopen the staged scene to verify the result before adopting it.

**Cancel bake check** clears the dock's staged check. Cancel an active bake in Godot itself. A scene change, scene path change or Live Link reconnect also clears the pending check. After a failed check, stage a fresh destination if Godot already wrote the previous file.

Legacy image fallbacks can use an existing project-local `res://` image. Save local textures and HDR skies in the Godot project and reference them through the Inspector. The bridge uses received image bytes when available. Native bake destinations use a fresh `.lmbake` file under an existing project folder.

## Pair one saved Blendity project

In a fresh Godot scene, add a String project setting named
`blendity/sync/pair126`. Paste the exact `project/branch/scene` string shown
by the paired sender. Reconnect. Wait for **Paired** in the dock before
editing. Save the scene to keep its scope, owner inventory and revision
records. A different scope requires a different destination scene. Never
reuse an existing unpaired Live Link tree for a new pairing.

Leaving the setting empty keeps the original protocol on unpaired scenes.
The paired profile uses standard material records, PNG maps and static GLB
edits. It reserves hello space for AC2 and skips optional descriptor,
lighting, bake, bulk and return-edit extensions. Rigs and unsupported maps
need exact sender fallback. Preview nodes are temporary and excluded from
scene saves. Disconnect before baking. Reconnect for a fresh exact snapshot
if a transfer fails.

Removing linked nodes locally pauses sync. Choose **Restore missing** to
request a new snapshot or **Unlink missing** to ignore those owners in this
scene. Save to persist the decision. The buttons apply to all missing owners.
Automatic restore requires both automatic mode on the sender and a Boolean
`blendity/sync/automatic_restore126` enabled here. Ordinary Scene Tree removal always keeps the source safe.
For a two-way connection with a complete catalog, select one top-level linked
leaf and use **Remove selected link locally...**. This removes it in Godot
with editor Undo. Choose **Keep source** for Restore or Unlink. To also
request source deletion, confirm here and separately in Blendity. A pending
request has no effect on the source until Blendity approves it.

Explicit source removals block further edits until a newer explicit restore.
The native copy stays in place. Set Boolean `blendity/sync/archive126` to true
to allow reversible hiding of generated mesh leaves in automatic or two-way
mode. Parents, local overrides and physics children remain visible. Inventory
absence alone never hides an object. Inspect `blendity_inventory126` metadata
on the link root for missing and retained IDs from the last inventory.


### Paired Recovery

Save the Godot scene first. After a complete catalog126 inventory, the receiver stores private copies
of validated final GLB and PNG updates up to 16 MiB each (up to 512
active files and 256 MiB per saved catalog, 4096 files and 1 GiB including
Recovery) under
`user://Blendity126/<scope>/Meshes` or `Textures/{Color,Normal,Masks}`.
The project directory, saved scene path and pair determine the scope.
A copied scene cannot manage the original's files. Save the scene to
retain the link root's `blendity_files1317` records across editor restarts.
Embedded materials and original project files stay where they are.

Enable `blendity/sync/archive126` locally to move these copies into
`Recovery` on the next complete inventory following an explicit source
delete. A verified replacement final also moves earlier private versions
to Recovery. Undo the deletion in Blendity to restore the active copies on
sync. Godot renders the embedded resources from the live stream or saved
scene. These private payloads are separate from the rendered resources. Permanent
expiry also requires local Boolean `blendity/sync/expire126`. It runs on
later complete syncs after the Blendity project's retention period (default
seven days). Set the local integer `blendity/sync/retention_days` to
override it in this project. Zero permits expiry at the next check.
Edited bytes, conflicts and interrupted writes are left alone. Moving a
project directory or losing unsaved scene metadata can leave private
copies outside automatic management.
