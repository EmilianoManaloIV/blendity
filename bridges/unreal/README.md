# Blendity Live Link for Unreal

[First sync, lighting presets, recovery and downgrade](../../docs/guides/live-link-125.md#unreal)

An Unreal Engine 5.3+ editor plugin (C++) that keeps actors in the open level in step with the scene open in Blendity,
as you work (task 0277; the protocol is [docs/LIVELINK.md](../../docs/LIVELINK.md)). One way: Blendity is the source.

**Status:** tested in Unreal 5.8.4 (2026-10-29). BuildPlugin builds it, `Blendity.LiveLink.Replay` passes with no
warning, and in the editor it connected by itself, through the discovery file, to a stand-in Live Link. Its protocol
layer is also compiled and tested in Blendity's own suite on every build. Building it needs the .NET Framework SDK 4.6
or newer (Visual Studio Installer > Individual components > .NET Framework 4.8.1 SDK), and a short package path: Unreal
refuses paths over 260 characters (`-Package=C:\uebl\pkg` works).

## Install

In Blendity, open **Window > Live Link > Preview Bridge Changes** and choose the destination
to inspect versions and file changes before installing. To check the connection afterwards,
enter `livelink peer unreal` in the Blendity console. Verify a lamp move in the destination.
**Reconnect all** interrupts the other bridges too.

The project must be a C++ project (a content-only one: Tools > New C++ Class once), so Unreal can build the plugin.

- **From Blendity:** Window > Live Link > Install a Bridge > Unreal Project..., and pick the folder with the
  `.uproject`: the plugin goes into `Plugins/BlendityLiveLink` and is enabled in the `.uproject`.
- **By hand:** `python tools/package_bridges.py` makes `BlendityLiveLink-unreal-<version>.zip`; unzip it into the
  project's `Plugins` folder and enable it in Edit > Plugins.

Unreal builds it when the project opens.

## Use

With Auto Connect on (Window > Blendity Live Link; on by default) it connects whenever Blendity's Live Link runs -
Blendity starts it with itself and writes `~/.blendity/livelink.json` saying where - and after Blendity closes or
restarts it waits for it again. Disconnect holds it off until Connect; a port overrides the file's.

The actors appear in a folder "Blendity Live Link" of the World Outliner, transient (the level isn't changed by them).
glTF's (x, y, z) in metres is Unreal's (100 z, -100 x, 100 y) in centimetres: Blendity's front is Unreal's +X.

| Blendity | Unreal |
|---|---|
| objects, hierarchy, transforms | actors attached as the objects are parented |
| meshes, modifiers applied | transient static meshes, a section per material slot |
| vertices moving | the mesh rebuilt with the moved positions, normals worked out again |
| materials | dynamic instances of a material made in code (a Color times a BaseMap texture, round 377) with the base colour and the Base Map from its bytes (metallic and roughness not yet) |
| lights | directional, point and spot lights attached to their objects |
| cameras | camera actors, Blendity's vertical field of view turned into Unreal's horizontal one at 16:9 |
| the look (round 376) | a SkyLight captured from the level (tinted, the ground as its lower hemisphere), an Exponential Height Fog (approximating Blendity's linear fog) and an unbound Post Process Volume (exposure bias, Bloom, Vignette, contrast, saturation); adopted again on a reconnect |
| armatures and bones | empty actors posed as the bones (skinned meshes come across as moving vertices: the bridge doesn't say "skins") |
| clips (round 379) | not yet: the poses keep streaming |
| LODs and colliders (round 380) | the static mesh's own LODs (LOD i from Blendity's screen[i-1]); simple collision (box, sphere, sphyl, convex), Mesh as complex |
| VRChat setup (round 381) | not taken (VRChat is Unity's) |

## Test

- In Blendity's suite (every build, Windows and Linux): `tests_round297` replays the recorded session through
  `BlendityLinkProtocol.cpp`, checks every mesh, the deform, the axes and the discovery file.
- In Unreal: Session Frontend > Automation > `Blendity.LiveLink.Replay`, or
  `UnrealEditor-Cmd <project> -ExecCmds="Automation RunTests Blendity.LiveLink.Replay; Quit" -unattended -nullrhi`.
- **Live:** `Blendity.LiveLink.LiveSession` checks what the plugin's own connection made in the editor's level from a
  running Blendity. Blendity's suite runs it with `BLENDITY_TEST_BRIDGE`, with a short `BLENDITY_TEST_DIR` (see
  [LIVELINK.md](../../docs/LIVELINK.md#testing-a-bridge-live-round-318)). Run on 2026-10-29: LIVE OK.
- **What the live run found:**
  - The link dropped whenever Blendity was quiet. A non-blocking peek with nothing to read also succeeds with 0 bytes,
    so the plugin took it for a closed connection, and reconnected and re-synced every 2 seconds. It now asks the
    socket whether it is readable with nothing pending.
  - A deform of a 32,514-vertex mesh took 259 ms a frame. It now changes the kept mesh description's positions in
    place, builds without CPU data or collision, and builds once more with them half a second after the deforms
    stop: 145 ms. Unreal's own static-mesh build (about 75 ms) is most of what is left.
- **Install a Bridge:** a content-only project with the plugin from Install a Bridge builds
  (`Build.bat UnrealEditor Win64 Development -Project=<project>`), opens, and its replay test passes.

## Send to Blendity (round 374)

The dock tab's **Send to Blendity** (or **Send Selected**) writes the level as a snapshot (docs/LIVELINK.md):
- **The model:** Unreal's FBX export, run as an automated task with no options dialog.
- **snapshot.json:**
  - each actor's transform in Blendity's axes;
  - lights and cameras in Live Link's fields;
  - a Blueprint's class path.

It goes into the inbox Blendity's Live Link names, and Blendity imports it within a second. Without Blendity
running, it goes to `Saved/Blendity`, to drop on Blendity. Live Link's own actors are never sent back.

## Compound collision replay (0868)

Live Link applies a complete snapshot of boxes, spheres and capsules to the generated transient mesh. The [shape names](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Engine/FKShapeElem) beginning with `BlendityLink:` are reserved for the bridge. IDs stay decimal strings. Wire positions in metres map to Unreal centimetres (100z, -100x, 100y). Capsules use the cylinder length after subtracting both caps. A malformed compound, a removal or an explicit negative presence flag retires the generated collision.

Keep permanent gameplay edits on separate components. The bridge retains unrelated primitive shapes across ordinary collision refreshes and static mesh rebuilds. Live actors and meshes remain transient. Replacing the actor or switching to a deforming mesh can discard edits made inside its transient body. The replay test exercises the body setup in the editor. It does not certify packaged gameplay physics or asset export.

## Auto Colliders (0964)

The plugin offers static AC2 sets to compatible senders. An owner's complete shape set must fit the sender's 1 MiB message budget. Update both ends for sets larger than 64 shapes. A convex piece needs 4 to 64 distinct vertices and at most 124 outward triangles. Unreal cooks each transformed point cloud separately. Keep owner scale uniform in magnitude. A mirror stays on the owner.

Use layer 0 for WorldStatic, 1 for WorldDynamic or 2 for Pawn. Set the corresponding mask bits to block those channels or enable Trigger to overlap them instead. Unselected channels are ignored. The default all-bits mask includes all Unreal channels. Both components need overlap events enabled for callbacks. Responses apply to the entire linked component, including any manual shapes inside it. Keep independent collision on separate components.

Use one layer, mask and trigger mode per owner and the default physical material. Unsupported sets, including mixed responses, moving bodies, unmapped filters and material overrides, retire the linked shapes. A visual mesh alone has collision disabled. Both simple and complex queries use the authored primitive shapes. Choose an explicit Mesh collider for triangle collision. Reconnect to restart sequence tracking after a conflict. A queued message does not confirm a successful Chaos cook.

For verification run Blendity.LiveLink.Replay, then repeat with two live owners in a scratch level. Mirror one owner, reconnect, trace both jambs and the gap with simple queries and check the overlap callback with a Pawn. Remove only the mirrored set and confirm the second owner still blocks.

## Preview and bake volume groups (1044)

Open **Window > Blendity Live Link** while connected. Each resolved group appears
as an editor-only actor labeled **Volume Preview**. The preview shows primitive
outlines and convex vertices. It has no collision or gameplay callbacks.

Use **one Blendity scene per Unreal level**. Group IDs are scene-local. Two
different source scenes can assign the same ID, and baking the second into
the same level can overwrite the first group's shapes and effects.

Choose **Bake or Update Blendity Volumes**, then save the level. Baked actors hold
world-space copies of the shapes. Use a loaded, unlocked, non-partitioned editor level outside Play.
The action matches the group's decimal ID in the current level and updates the
same actor even when its label changes. Local Blueprint bindings stay on that
actor. Resolve duplicate IDs in the target level before baking.

Removing a group in Blendity clears its preview. Use the bake action again in
that session to clear the baked group's generated shapes and effects while
keeping the actor and local bindings. Disconnecting discards previews and
incomplete input. A baked level keeps its last saved volumes until the next
explicit update. If you deleted a group before reconnecting, remove its old
baked actor in Unreal or reconnect to the source and retire the group while
Live Link is active. An absent record alone cannot identify a deliberate removal.

The **Blendity.LiveLink.VolumeBake** automation exercises the editor actor path
in a scratch world. Run the existing **Blendity.LiveLink.Replay** alongside it
when checking collision and legacy scenes.

## Bake a linked scene (1313)

For a permanent snapshot, connect a saved scene to a clean, unlocked, non-partitioned editor level. Wait for synchronization and deformation to finish. Choose **Bake Scene Assets and Disconnect** in Live Link. This writes new mesh, material and texture packages under a fresh folder in /Game/Blendity. **Save the level** to keep the actors, hierarchy and camera or light parts. Until you choose Bake, the linked previews stay transient.

The snapshot is independent of future connections. Use a separate level for another snapshot with the same owner IDs. Local overrides, conflicting IDs and incomplete mesh bindings block baking. A failed write can leave new assets in the generated folder. Check references before removing them. Environment previews and volume groups are separate from this operation.
