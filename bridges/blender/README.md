# Blendity Live Link for Blender

[First sync, lighting presets, recovery and downgrade](../../docs/guides/live-link-125.md#blender)

An add-on that keeps a collection of the open Blender scene in step with the scene open in Blendity, as you work
(task 0173; the protocol is [docs/LIVELINK.md](../../docs/LIVELINK.md)). One way: Blendity is the source.

## Install

In Blendity, open **Window > Live Link > Preview Bridge Changes** and choose the destination
to inspect versions and file changes before installing. To check the connection afterwards,
enter `livelink peer blender` in the Blendity console. Verify a lamp move in the destination.
**Reconnect all** interrupts the other bridges too.

Blender 4.2 or newer (tested with 5.2.2: both tests below, and on 2026-10-29 a live connect to a running Blendity).

- **From Blendity:** Window > Live Link > Install a Bridge > Blender. Blendity finds Blender, copies the add-on into its
  extensions and has Blender enable it.
- **By hand:** `python tools/package_bridges.py` makes `dist/bridges/blendity_livelink-<version>.zip`; in Blender, Edit >
  Preferences > Get Extensions > the drop-down arrow > Install from Disk, and pick it.

## Use

Nothing to do: with Auto Connect on (the add-on's preferences; on by default) it connects whenever Blendity's Live Link
runs - Blendity starts it with itself and writes `~/.blendity/livelink.json` saying where - and after Blendity closes
or restarts it waits for it again. View3D > Sidebar (N) > Blendity shows the state ("Connected to Blendity
(SampleScene)"). Disconnect holds it off until Connect; a port in the preferences overrides the file's.

The objects appear in a collection "Blendity Live Link". Each has its Blendity id as the custom property
`blendity_id`; nothing else in the file is touched. Disconnect leaves them there; connecting again brings them up to
date (and removes what Blendity deleted meanwhile).

## What comes across

| Blendity | Blender |
|---|---|
| objects, hierarchy, transforms | objects with the same parents (Y up turned to Z up, as Blender's glTF importer does) |
| meshes, modifiers applied | meshes with Blendity's own vertices, triangulated, UVs, custom normals, a material per slot |
| vertices moving (Edit Mode drags, skinning, physics) | the mesh's vertices moved in place |
| PBR materials and their textures | Principled BSDF with image textures loaded from the pixels Live Link sends (round 377: painted and procedural ones too): Base, Normal, Metallic, Roughness and Emission |
| Toon materials | a cel setup (Shader to RGB, a constant ramp of Toon Bands, the shadow colour): EEVEE; every toon field is in the material's custom property `blendity_toon` |
| lights | sun, point, spot and area lights; strength as Blendity's path tracer gives it (a sun of intensity 1 is pi W/m2) |
| cameras | the same vertical field of view, clipping, orthographic size, physical lens |
| the look (round 376) | a "Blendity Live Link" world (the Gradient as a ColorRamp, the sky, an HDRI; fog as the mist pass), the scene's exposure and view transform, a compositor node group for the fog, Bloom, Color Grading and a Vignette; the scene's own world and compositor kept and put back when the link stops |
| armatures and bones | empties posed as the bones; a skinned mesh (round 378) has an armature whose bones copy them, vertex groups and an Armature modifier, its keys as shape keys |
| clips (round 379) | an Action named for the clip, a slot per object (location, rotation_quaternion, scale), kept with a fake user, not assigned |
| LODs and colliders (round 380) | the group and collider as custom properties; levels as hidden children `<name>_LOD<n>`; a wire empty for a box or sphere collider |
| VRChat setup (round 381) | not taken (VRChat is Unity's) |

### Exact mesh updates and shared data

The linked object stays in its collection when an exact mesh update replaces its data. Inspect the material
assignments in **Material Properties** and the corner maps in **Object Data Properties > UV Maps**. The bridge
uses `UVMap` for the primary map and `Blendity UV2` for a received lightmap map.

A shared, linked, overridden or Edit Mode datablock keeps its last complete data. A Blender object relinked
outside the mirror collection stays under local control. A copy of the mesh outside the mirror collection can
be edited independently with **Object > Relations > Make Single User > Object & Data**. A rejected replacement
leaves the last complete geometry available. Undo refreshes the connection and reopening adopts saved mirror
objects on the next connection. When the sender omits its slot list, local materials on a saved mesh do
not constrain incoming face slot indices. A declared sender list must cover the face slots of each mesh the bridge applies.
The bridge ignores updates to protected or shared LOD children.
Replaced or deleted generated data is retired when the bridge can verify its ownership and Blender has no users for it. Blender manages other orphan datablocks.

For an isolated background check of the receiver, run
`blender -b --factory-startup --python-exit-code 1 -P tests/artist126/blender/scene_native.py`.
The fixture uses a temporary .blend and includes an Undo, save and reopen sequence.

### Probe metadata and texture files

View the most recent lighting result in **View3D > Sidebar > Blendity**. On the linked object, **Object
Properties > Custom Properties** contains `blendity_probe_reflection`, `blendity_probe_irradiance` or
`blendity_probe_group` as JSON. Positions use Blender world coordinates in metres. Groups keep their
authored order, enabled state and deringing settings. Reflections retain their placement, influence
and capture settings. A sync clears old bridge-owned probe metadata before the sender replays it.
Set the object's `blendity_override` property to keep its local probe metadata.

| Render engine | How to use the placement metadata |
|---|---|
| EEVEE | Place a local Sphere probe for reflections or a Volume probe for diffuse light. Capture or bake in EEVEE. |
| Cycles | Use path-traced lighting and reflections. The imported placement is reference metadata. |

The bridge stores placement metadata and skips source probe samples. The VRChat Light Volumes bake
format is available through the Unity bridge. Blender's legacy light and lightmap paths still apply
through their existing receiver handlers.

For atlas previews and local lightmap bakes, inspect the lightmap UV layer in the **UV Editor**. Each triangle
must have area inside the unit square. Triangles on the same object can touch at an edge or point.
If Blender reports overlapping or degenerate UV2 triangles, correct the lightmap unwrap and retry.
A rejected atlas update keeps the previous preview. The bridge checks up to 100,000 triangles per
object and stops if a dense layout exceeds eight million bounding box and triangle checks.

A received PNG is packed into the Blender file. If the sender supplies a file path and no image bytes
are available for that map, the image stays external and the file must remain accessible. Data maps
such as normals use their own Non-Color image. If a replacement map cannot be loaded, the sidebar
reports it and the previous material remains assigned. A material arriving for the first time uses its
available maps and factors until the missing image arrives.

For an isolated check of metadata, packed-image reopen and external files, run
`blender -b --factory-startup --python-exit-code 1 -P tests/artist126/blender/lighting_native.py`.
The fixture uses a temporary .blend and compares the status for the same probe group in both engines.

## Send to Blendity (round 374)

The sidebar panel's **Send to Blendity** (or **Selected**) writes this scene as a snapshot into the inbox Blendity's
Live Link names: the glTF exporter's model plus snapshot.json with the lights, cameras and custom properties.
Blendity imports it within a second. Blendity's own `import <file>.blend` uses the same writer through
`blend_to_snapshot.py`. Objects Live Link made from Blendity's scene are never sent back.

## Test

`auto_connect_test.py` (task 0275) runs the add-on against `tools/livelink_fake_server.py`, a stand-in Live Link:
connected with no port typed, the session applied, found again after a restart on another port, the hello sent.

    blender -b --factory-startup --python-exit-code 1 -P bridges/blender/auto_connect_test.py

`smoke_test.py` replays a recorded session (`tests/fixtures/livelink_stream.bin`, which the C++ suite records and
checks) through the add-on in a headless Blender and checks the scene it leaves:

```
blender -b --factory-startup --python-exit-code 1 -P bridges/blender/smoke_test.py
```

`live_session_test.py` follows a running Blendity: Blendity's suite runs it with `BLENDITY_TEST_BRIDGE` (see
[LIVELINK.md](../../docs/LIVELINK.md#testing-a-bridge-live-round-318)). Run on 2026-10-29: LIVE OK, the longest tick
4.3 ms while a 32,514-vertex mesh deformed.

## Compound collision metadata (0868)

A doorway arrives as one JSON property named `blendity_collider` on the linked object. Read the parts list even though the legacy shape says none. Each entry keeps its decimal part ID, local centre, full size, XYZW rotation, radius and total height in Live Link coordinates (metres, glTF Y up). To convert into Blender space use (x, -z, y) for positions, (x, z, y) for dimensions and (w, x, -z, y) for quaternions.

This is metadata only. No compound rigid bodies or preview objects are created. The next valid snapshot replaces the whole property. A malformed compound, removal or explicit negative presence flag clears it. The smoke test exercises reconnect and preserves unrelated children. The reserved custom property is managed by the bridge.

### Version 2 snapshots

Updated Live Link peers accept more than 64 parts on a single owner. Each v2 snapshot must fit in one 1 MiB message. Reconnect after updating both ends. Older peers may still restrict the part count.

The bridge advertises metadata mode. For a v2 set, parse the same property as JSON and look for `t` equal to `colliderSet` and `v` equal to 2. The snapshot keeps the owner ID, sequence, source fingerprint, motion and complete local parts. Keep decimal string IDs intact. Hull vertices are part-local, with zero-based triangle indices. Apply the part rotation and centre before the linked object's transform.

Motion, triggers, physics materials, layers and masks are recorded only. Blender does not simulate them. A newer removal or unavailable record clears the property. A conflicting sequence or malformed v2 event stops the connection for a fresh sync. The last saved data may be stale until then.

Run `blender -b --factory-startup --python-exit-code 1 -P bridges/blender/ac123_test.py` to replay replacements and deletion across a temporary file save and reopen.

### Volume groups (1.2.4)

Select a linked object and expand **Object Properties → Blendity Volume Groups**. Group IDs distinguish matching names. Each entry lists the profile IDs, received purposes and keys, and only the members on this object. Unresolved profiles have no received effect. The bridge stores these records as version 1 JSON in the reserved object property `blendity_vg1`. Analytic coordinates remain in Blendity owner-local metres. Trigger references require a matching AC2 source and trigger part.

Saving the .blend keeps the last received metadata offline. A new sync replaces it, including when connecting to an older sender without groups. Removal or loss of an owner retires the affected group across linked objects. Blender does not run gameplay, open profile assets or create physics from these records. Run `vg124_test.py` with Python for protocol checks or with factory background Blender for save and reopen coverage.
To bound memory use, the bridge rejects a group if copying its shared settings across its owners would exceed 16 MiB. The console reports rejected groups.

## Paired project sync (1.2.6)

Disconnect first. In the Blendity sidebar, paste the project/branch/scene code displayed by Blendity into **Project pairing** and choose **Connect**. Use a trusted local sender. This is a scope check, not authentication. Pairing disables automatic discovery connections. Clear the field to return to legacy delivery. The paired collection is separate, so hide any older mirror when comparing.

A cyan wire overlay or a small PNG swatch shows the latest preview in the viewport. The last complete mesh and material stay in the scene until the replacement arrives. Save the file to retain the paired inventory and revision history. Paired mode uses editable glTF material fallback with PNG maps, including alpha. Shared or ambiguous map routes need sender fallback. It does not offer HDR, negotiated effect baking, or bulk extensions.

When a linked object is missing, **Restore** reconnects to request the current source snapshot. **Unlink** stops following that owner. Automatic restore needs a current inventory naming the source object. With catalog v1, confirm the original removal in Blender to start replay. A missing object alone cannot identify a user action. With a catalog-capable sender, two-way mode also lets you confirm a removal witnessed during the current connection. Request source deletion in Blender and review it separately in Blendity. Cancel a pending request from the sidebar. Moving an object to another collection does not count as deletion. A scoped source deletion hides the owned object for an explicit restore. Absence from a snapshot never authorizes removal. Use the blendity_override custom property on a linked object before local edits you want to retain.

Use the legacy connection for animation, rigs, LOD children, colliders, lighting and scene look. Those handlers can affect data outside the paired mesh and material inventory. A source Undo after reconnect requires the sender to issue an explicit restore for a previously archived owner.

### Paired recovery

The mirror collection stores a catalog grouped into Meshes, Materials, Textures and Recovery. Its IDs travel with the native data-blocks inside the blend file. Replacing a generated mesh pins the old data with a Blender fake user. A matching complete inventory and verified replacement make it available under **Recovery / Meshes**. **Keep in Meshes** returns the original data-block to the normal catalog and leaves it available in the mesh picker. Assign it to a local object if you want to compare versions. Save the blend file to preserve these choices.

Blendity supplies the project retention setting, seven days by default. After that interval, Blender asks for local confirmation before deleting an eligible mesh. Only confirm if you know no other file links to it. Blender cannot enumerate other files that may link into this one. Edited or referenced meshes, meshes with materials, and uncertain data cannot expire automatically. Materials and packed textures are indexed for reference tracking and have no expiry action.
