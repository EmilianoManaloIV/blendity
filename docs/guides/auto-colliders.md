# Auto Colliders

A wall needs to stop a player while its doorway lets them through. A compound collider uses several simple shapes on one object to do both. Check the empty space as carefully as the solid surfaces.

## Estimate collision cost

Select a finished static mesh outside Play and Edit Mode. If setup is hidden, choose **Inspector > Add Component > Auto Colliders**. Opening setup assigns no collider.

- For one eligible mesh, **Auto Fit Collision** applies the chosen fit immediately. Check the report and inspect openings in Play. Undo restores the previous state.
- For several meshes, choose **Preview Selected Objects**. Review the results and check the ready rows you want. Choose **Apply Checked Objects** to save those fits or **Cancel Batch** to discard the preview. Failed and unchecked rows stay unchanged.

Auto compares a zero-padding fit against the evaluated triangle count. It prefers one exact shape. For exact compounds it budgets eight exposed triangles per shape, including joined stair treads. This favors repeated contacts. If most queries are rays, compare a Mesh override on your target platform. These are estimates of relative work. Actual performance depends on the physics engine, how many contacts occur and the spatial distribution of shapes. A sampled fit or a failed decomposition favors the static mesh. A positive part budget can therefore change the choice.

For example, the 20 treads of an L stair replaced 171 triangles in the Northlight test scene. The previous estimate chose Mesh. The new estimate keeps the treads. In Unity 2022.3.22f1 Play Mode, the combined straight, L and U stair test took 13.3% less simulation time with boxes. In a larger mix of 27 objects, simulation took 10.5% less time while downward rays took 5.8% longer than the previous choices. The new selection matched hand tuning on that subset.

These are median paired changes from 12 rounds with 96 moving spheres on matching surfaces. The test rebuilt static shapes directly in Unity. It excluded cooking, rendering and transfer. See the transfer requirements below before using a large compound in another editor.

**Auto Fit Collision** leaves existing single colliders, disabled, manual and advanced sets and moving bodies alone. Use the switches below to override its decision. Recheck the fit after editing the geometry. Live Link support differs between receivers, particularly for triangle meshes, mixed sensors and solids, and compounds above the transport limit.

## Choose collision per object

Select one completed mesh or Blockout result. Exit Play and Edit Mode. If setup is hidden, choose **Inspector > Add Component > Auto Colliders**. Finish or cancel any preview.

- **Trigger Box** creates a nonblocking bounds sensor for a static object. Move or scale the Trigger Box child to cover just the desired area. The box keeps that size when you edit the source. For advanced sets with existing triggers, **Trigger Volumes** toggles those saved parts.
- **Primitive Colliders** applies a basic fit or restores saved solids. Use **Preview Colliders** first to inspect gaps. An object with a Rigidbody starts with a single box. Sets containing convex hulls use **Solid Shapes**.
- **Mesh Collider** uses the triangles of a static object. Use it for shapes that simple fits cannot preserve. It replaces solid contacts while keeping the previous shapes available. Turn off embedded advanced triggers first. A separate Trigger Box can stay active. To restore a trigger-only set, turn Mesh off and turn Trigger Volumes back on. If there was no prior fit, **Box Collider** replaces the mesh with one box, which may close openings.

Turn off unused categories to remove their contacts. Preview visibility only changes what you see. Check the saved fit after changing the mesh. For a lightweight scene start with the fewest shapes that preserve the route and check the result in Play.

## Start with a crate

Use a scratch project. Save your work before **File > New Scene**. In each new scratch scene, delete the starter **Utah Teapot** and **Plane** in the Hierarchy so they cannot overlap the example. Press **Ctrl+K**, search for **Console** and open it. Run `create Cube`. Select only the new cube in the Hierarchy. Outside Play and Edit Mode, run `position 10 0 0`. Frame the selection in the Scene view. If setup is hidden, choose **Inspector > Add Component > Auto Colliders**.

1. Choose **Advanced Preview** and the **Props** preset. Set **Padding (m)** to zero, **Avatar radius (m)** to 0.30 and **Avatar height (m)** to 1.80.
2. Click **Generate Preview**. Wait for **Pending preview. Apply to save changes.** Set **Preview** to **Collision only** and leave **Trigger (overlap only)** off. A trigger detects entry without acting as a wall. Inspect the collision outline from the top and side. It should follow the faces without a shelf sticking out. If you see a refusal, use the [repair table](#repair-a-fit).
3. Expand **Route clearance**. Enter world XYZ coordinates in metres for **Start feet** and **End feet**. Try `7 0 0` to `13 0 0` and click **Check Supported Segment**. Expect **Blocked** through the cube. Change both Z values to 4 and check again. Expect **Clear** beside it. This isolated test assumes support at Y = 0. It checks only the previewed object. It cannot find supporting ground or see other objects.
4. Click **Cancel and Return to Basic**. Check that nothing new was applied. Reopen **Advanced Preview**, repeat the settings and choose **Generate Preview**, then **Apply Pending Parts**. Undo once and check that the previous state returns. Preview and apply again.
5. Save the scene, reopen it and select the cube. Look for **Advanced compound saved. Check before Play.** Click **Check Applied Geometry**. Expect a part count and **Geometry matches.** This checks the saved geometry, competing single Collider and Rigidbody compatibility. It cannot confirm Play contacts. If you see **Jolt skips this object**, use the repair table before testing. A preview alone is temporary. Repeat this apply and reopen check for each example below.

In the advanced **Collision only** preview, red outlines show solid collision and green outlines show trigger volumes. The legend counts each type. These colors apply only to the preview.

**Show Preview** hides or restores a pending preview without discarding edits. A preview alone never creates contacts. For a single shape, choose **Add Box Collider** on a mesh with no collider. For multiple shapes, apply the fit instead. Play requires an enabled collider component.

**Collision Enabled** switches the saved collider off or on for Play. It controls the same setting as the checkbox in the component header. It preserves the saved shapes and supports Undo. Apply any pending edits first because changing a saved component invalidates the preview. To delete the component, use its header menu and choose **Remove Component**. A single Collider takes priority over a compound, even when the single Collider is disabled.

For a basic fit on a fresh mesh, choose **Cancel and Return to Basic** if advanced controls are open. Use **Preview Colliders**. Red wires show the proposal. After you apply or cancel, saved collider wires retain their usual green color. Select **Part** and adjust **Center** or **Size** on a box to make a manual override. **Cancel Preview** discards it. **Apply Compound** or **Replace Compound** commits the whole set in one Undo step. Save a copy before replacing manual work.

## Refit after editing

In **Advanced Preview** on a fresh mesh, turn on **Automatic refit preview** to refresh a pending preview after a geometry change. For a Basic fit, return to **Preview Colliders**. For a saved compound created in **Advanced Preview**, choose when to refit under **Collision updates**.

- **Adaptive** waits for the edit to finish. **Continuous** can request a new fit during editing.
- **Manual** leaves the saved fit outdated after a geometry change. Choose **Regenerate** to preview a replacement.

Check the replacement shapes and openings, then choose **Apply Pending Parts** to update the saved compound. Use **Check Applied Geometry** on an enabled advanced compound before Play.

## Fit a group of rooms

Keep **Parts (0 auto)** at zero to let Basic or Architecture use enough shapes for the openings. A positive value sets a budget per object. In a batch, **Scene (0 auto)** controls the total count. Simulation cost, fitting work and scene record size still have separate safeguards.

For a large layout, check a doorway in both directions. Check that a taller player encounters its lintel and that the floor and window sill block movement. The volume of air inside a room stays empty. Add a separate trigger if you need to detect entry.

Update both Blendity and your Live Link bridge to transfer compounds above 64 parts. Unity, Godot and Unreal receive supported native shapes. Blender stores collision metadata. The complete owner must fit the negotiated message budget (at most 1 MiB for v2). Older receivers can still advertise a smaller limit. If a set is unavailable, split the structure into separate objects, refit each and check the seams.

Select room pieces or a folder in the Hierarchy. Outside Play and Edit Mode, choose **Inspector > Add Component > Auto Colliders** if setup is hidden. In **Auto Colliders**, check the proposed scope and choose **Select Blockout Result** or **Select Blockout Results**. The result includes the complete walls and cuts of each owning Blockout. Selecting two children of one Blockout targets that mesh once. To fit only a subset, keep that subset in a separate Blockout.

- For one static Blockout with rectangular rooms choose **Preview Colliders**, leave padding at zero and inspect the walls and doorways. Choose **Apply Compound** near the top of the successful preview. **Replace Compound** is shown for an existing basic fit. You can keep editing the rooms without baking.
- For several result meshes choose **Architecture** and **Preview Selected Objects**. Check the ready rows you want, then click **Apply Checked Objects**. Use **Cancel Batch** to discard the preview. If no ready rows are checked, the apply button stays hidden.
- If you edit a piece during preview, wait for the rebuild and preview again. If a room has a sloped or ambiguous boundary, try **Advanced Preview**. A static mesh can instead use a single **Collider** with **Shape** set to **Mesh**.

## Keep a doorway open

Select the wall or room in the Hierarchy. In the Scene view the active collider's hidden edges are faint and exposed edges are brighter. The X-ray preview keeps the mesh visible. Choose the isolated collision view to remove the background. The wire display does not change what a player can walk through.

For a building, give each wall and floor that needs contact an explicit collider. A single solid box around a room blocks its interior. Keep separate shapes on each jamb and above the doorway, then walk through from both sides. For a large world, inspect one section at a time and test the seams between sections. See [Transfer collision shapes](collider-transfer.md) for engine limitations.

Start another new scene. In the Console run one line at a time. Keep each new selection so the second room joins the first and the door cuts their shared wall. Keep the pointer over the Console while adding the door. Wait for each rebuild before continuing.

```text
blockout draw room auto at 0 0 0 normal 0 1 0 size 4 4 2.6
blockout draw room auto at 4.2 0 0 normal 0 1 0 size 4 4 2.6
blockout add door
blockout bake
```

Select the baked Blockout mesh in the Hierarchy outside Play and Edit Mode. If setup is hidden, choose **Inspector > Add Component > Auto Colliders**. In **Advanced Preview**, choose **Architecture**. Set **Avatar radius (m)** to 0.30, **Avatar height (m)** to 1.80 and padding to zero. Click **Generate Preview** and set **Preview** to **Collision only**. Look through the door from both rooms and down from above. Check both jambs, the lintel and the floor. Reject any box spanning the opening, even if every sampled vertex is covered.

With the preview pending, open **Route clearance**. Enter foot positions on opposite sides of the doorway. A floor in the same preview counts as an obstacle. Touching it can report **Blocked** because the capsule needs 0.02 m of reserve below it too. For a diagnostic check across a level floor, place both feet 0.03 m above the fitted floor and check the straight segment. This also raises the head by 0.03 m. Test actual footing and headroom in Play. If the result names a blocking part, step through **Part** until the shape label shows the same #ID. The selector counts list positions, which can differ from IDs. Treat **Caution** and **Unknown** as unresolved. Once the segment is clear, **Require Segment Until Apply** can protect it during edits. Wait for **Segment required until Apply or Cancel.** A failed replacement leaves the previous requirement in place. Cancel discards the pending edits and requirement.

**Doorway width.** For a 0.30 m radius and 0.02 m reserve on each side, allow more than 0.64 m between collision faces. If padding extends each jamb 0.01 m into the opening, the original opening needs more than 0.66 m. Count padding only once. Equality leaves no extra room. Check headroom and turns separately.

**Fit limits.** Before generating a preview, you can edit two distances in **Advanced Preview**. For **Architecture**, **Max missed (m)** defaults to 0.020 and limits how far the mesh can stick out beyond the collision shapes. **Max excess (m)** defaults to 0.010 and limits how far collision can extend beyond the mesh.

Keep **Padding (m)** at zero for this walkthrough. Padding a box by 10 mm on each face moves its corners about 17.3 mm diagonally, which can exceed the default 10 mm excess limit. If a padded fit fails, reduce padding first and choose **Generate Preview** again. If a preview is still open, first choose **Cancel and Return to Basic** and reopen **Advanced Preview**.

For an optional comparison on a copy, try 0.010 m padding with the Architecture defaults for both distances. Then keep that padding and change only **Max excess (m)** from 0.010 to 0.020. This allows the 17.3 mm corner displacement, but also permits up to 20 mm of extra collision elsewhere. Generate a fresh preview and recheck the doorway and route before applying. A looser limit does not guarantee a fit or a clear passage.

**Reset Fit Defaults** restores the current preset's part limit, padding and both distances. **Apply Pending Parts** stores the fit settings with the compound. To reuse them, select that object alone and choose **Load Saved Fit Settings** in **Advanced Preview** before generating another preview. Resetting or loading settings leaves the avatar size unchanged.

If one jamb still intrudes, select it with **Part**, unlock it if necessary, adjust **Center (m)** or box **Size (m)**, turn on **Lock part** and recheck wall coverage. Preserve a copy of the scene before refitting. After any mesh change, preview again and compare your manual parts with the copy before replacing anything.

## Check the landing

In another new scene run these lines, then select the baked mesh outside Play and Edit Mode. If setup is hidden, choose **Inspector > Add Component > Auto Colliders**.

```text
blockout add stairs l 1 3 2 8
blockout bake
```

For simple boxes, keep a filled L stair or spiral as the only piece in its own live Blockout. Use **Preview Colliders** in Basic with automatic parts and zero padding. On an exact build without modifiers, the L landing includes the last lower tread. Each spiral tread uses three rotated boxes, with one more box for the post. Check their corners from above. They extend past the curved edges, especially near the post. Use Mesh collision if those clearances matter. Steps turning more than 45 degrees each and open L flights use the ordinary mesh fitting path.

To walk the result in Jolt Play, use a PlayerController with a kinematic Rigidbody, gravity and an upright, centered Capsule Collider. For example, use radius 0.30 m, height 1.80 m and speed 1.4 m/s. Start the center 0.905 m above the approach. W and S move forward and backward, A and D turn. Try both directions through the landing. Step up is set to 0.23 m and floor following reaches down 0.32 m. Clearance, tread depth and speed also affect traversal.

In **Advanced Preview**, choose **Stairs** and use the same player dimensions. Choose a **Stair shape**.

- **Automatic** tries a ramp first and can fall back to steps. **Ramp** requests a continuous slope. Allow enough **Max missed (m)** for one rise.
- **Individual Steps** requests separate treads. **Hybrid** uses one shared shape for players and props because separate filters are unavailable.
- For **Mesh** on a static stair, click **Use Mesh Collider** to apply triangle collision directly. Skip the compound preview and check the stairs in Play.

For the other choices on this fresh mesh, click **Generate Preview** and set **Preview** to **Collision only**. Inspect the side profile of both flights, then look down on the quarter turn. Each flight rises 1.5 m in eight steps, about 0.188 m per step. Check your player's step height for individual treads or slope limit for a continuous ramp. Watch for a lip at the first tread, a gap at the landing or a shape cutting across the inside corner.

## Check the result in motion

These commands create geometry. To test movement you also need a controllable player with collision and a supported physics runtime. Match its capsule, step and slope settings across tests. Provide level approach ground at the foot of the stairs and under the crate. Align the top of the ground with the bottom of the object. Place the player on that ground or inside the first room. In Play, walk around the crate and into a face, cross the doorway in both directions, then climb, turn and descend the stairs in their respective scenes. Check that walls stop you and open routes stay passable. Repeat after reopening.

The dependency-free simulator ignores advanced compound contacts, triggers, filters and materials. If you only have the Scene camera, a clearance prediction or a build without Jolt, record the physics test as unverified. Camera flight can pass straight through collision. A Quest cost preset also needs testing on the target headset.

## Repair a fit

| What you see | What to do |
|---|---|
| Single Collider kept. Remove it first. | Keep the original. Work on a duplicate and remove its single Collider only if you want to replace it. |
| Check openings. Reduce padding if blocked. | Reduce padding and preview again. Inspect narrow openings from both sides. |
| Sampled fit. Inspect thin walls and gaps. | Check thin walls for holes and empty space for excess collision. Zero missed samples can still hide a blocked door. |
| The object needs more parts | Set **Parts (0 auto)** to zero or increase the budget. If fitting still exceeds available resources, split the mesh into simpler closed pieces and check their seams. |
| Check saved compounds and scene budget. | Check existing sets for errors. Simplify collision across the scene to reduce total parts and simulation cost. Raising one object's limit can make this worse. |
| Cannot safely refit this saved set. Use its original tools. | Keep the saved version and its manual parts. Revisit the basic controls for a basic fit. Experiment with a separate copy. |
| Inputs changed. Preview again. / Stale preview. Generate again. | Wait for modifiers to finish, reselect the mesh and request a fresh fit. For **Manual**, choose **Regenerate**. Review the new preview before applying. |
| Jolt skips this object. | For an enabled advanced compound, expect no automatic triangle fallback. Refit stale geometry. Match an enabled Rigidbody with Moving Objects or use a static mesh with the body disabled. Check again before Play. |
| No active fit (basic) | Refit the basic compound before Play. |
| Inactive. Enable or refit the saved compound. | Turn on **Collision Enabled** and check the geometry again. |
| Play cannot resolve named physics materials. | For a static object, preview it individually. Unlock the affected part and clear **Material** to inherit before applying. |
| Play cannot resolve saved materials. | For a static batch, edit the affected object individually. For a moving object, keep the original. On a duplicate, return to basic controls, remove the compound and refit with **Moving Objects**. |
| Added or split parts may prevent later refits. | Save a separate scene before splitting. If refitting fails, return to that copy to preserve the original part associations. |
| Player passes through a visible part | Check trigger state and whether the player and object layers interact. Inspect the applied set and the receiving engine's collision display. |
| Unknown clearance or disagreement with Play | Check headroom, thresholds, avatar size and the whole approach. Keep the route unverified until you can reproduce the result. |

## Take the scene to an engine

**File export.** Match the fit's modifier settings, including **Apply Modifiers** for evaluated geometry. Choose OBJ, FBX, GLB or glTF. Give the mesh a unique name using letters A to Z, digits and underscores. Use the Console export option `colliders=unity`, `colliders=godot` or `colliders=unreal`. Use a static mesh without triggers, custom physics materials or custom collision filters. Moving or deforming sets can produce **Collider export cancelled.** Check any reported object and part IDs before retrying. Resolve stale geometry, duplicate names or unsupported properties in a copy. Named meshes can approximate curves. Check the imported collision separately from the render mesh.

**Live Link.** The table describes the intended capabilities of compatible version 2 bridges. Check your connected version. Bridge material mappings describe what a receiver can read. Leave **Material** empty for this editor walkthrough. A queued update has no receiver acknowledgement. An older bridge may handle basic compounds only. Unsupported sets can leave the object without generated collision.

| Receiver | Static collision | Limits to check |
|---|---|---|
| Unity | Primitives, hulls and triggers, including mixed sets | Match project layers and masks. Use a physics material GUID or a unique asset label such as `BlendityCollider-stone` for key `stone`. No moving sets. |
| Godot 4 | Primitives, hulls and triggers, including mixed sets | Use reciprocal filters and map PhysicsMaterial resources for solids in `blendity/physics_materials`. A zero mask clears the layer. No moving sets. |
| Unreal | Static primitives and hulls, solid or trigger per owner | Use uniform scale magnitude. Keep trigger state, layer and mask uniform per object. Responses also affect manual shapes on the same component. Use mask 0 through 7 or all bits set. Check layer 0 (WorldStatic), 1 (WorldDynamic) or 2 (Pawn). No mixed sets, material transfer or moving sets. |
| Blender | Metadata only | Inspect the stored `blendity_collider` data. No playable collision from this bridge. |

In a scratch receiver scene, compare shape count, position, orientation and size. Change one part, apply and reconnect. Check for duplicates. On the test copy, return to basic controls and choose **Remove Compound...** then **Confirm Remove Compound** and verify that generated shapes disappear and hand-authored children remain. Repeat the movement checks on each playable target. Record the build, bridge version, warning text and first point of disagreement.
