# Auto Colliders

A wall needs to stop a player while its doorway lets them through. A compound collider uses several simple shapes on one object to do both. Check the empty space as carefully as the solid surfaces.

## Start with a crate

Use a scratch project. Save your work before **File > New Scene**. In each new scratch scene, delete the starter **Utah Teapot** and **Plane** in the Hierarchy so they cannot overlap the example. Press **Ctrl+K**, search for **Console** and open it. Run `create Cube`. Select the new cube in the Hierarchy, leave Edit Mode and stop Play. Open **Inspector > Auto Colliders**.

1. Choose **Advanced Preview** and the **Props** preset. Set **Padding (m)** to zero.
2. Click **Generate Preview**. Wait for **Pending preview**. Set **Preview** to **Collision** and leave **Trigger (overlap only)** off. A trigger detects entry without acting as a wall. Inspect the collision outline from the top and side. It should follow the faces without a shelf sticking out. If you see a refusal, use the [repair table](#repair-a-fit).
3. Click **Cancel and Return to Basic**. Check that nothing new was applied. Reopen **Advanced Preview**, repeat the settings and choose **Generate Preview**, then **Apply Pending Parts**. Undo once and check that the previous state returns. Preview and apply again.
4. Save the scene, reopen it and select the cube. Look for **Advanced compound saved. Check before Play.** Click **Check Applied Geometry**. Expect a part count and **Geometry matches.** This checks the source mesh only. If you see **Inactive fit**, refit before testing. A preview alone is temporary. Repeat this apply and reopen check for each example below.

For a basic fit on a fresh mesh, choose **Cancel and Return to Basic** if advanced controls are open. Use **Preview Colliders**. Amber wires show the proposal and green wires show saved parts. Select **Part** and adjust **Center** or **Size** on a box to make a manual override. **Cancel Preview** discards it. **Apply Compound** or **Replace Compound** commits the whole set in one Undo step. Save a copy before replacing manual work.

## Keep a doorway open

Start another new scene. In the Console run one line at a time. Keep each new selection so the second room joins the first and the door cuts their shared wall. Keep the pointer over the Console while adding the door. Wait for each rebuild before continuing.

```text
blockout draw room auto at 0 0 0 normal 0 1 0 size 4 4 2.6
blockout draw room auto at 4.2 0 0 normal 0 1 0 size 4 4 2.6
blockout add door
blockout bake
```

Select the baked Blockout mesh in the Hierarchy. In **Auto Colliders**, use the advanced **Architecture** preset. Set **Avatar radius (m)** to 0.30, **Avatar height (m)** to 1.80 and padding to zero. Click **Generate Preview** and choose **Collision**. Look through the door from both rooms and down from above. Check both jambs, the lintel and the floor. Reject any box spanning the opening, even if every sampled vertex is covered.

For a 0.30 m radius and 0.02 m reserve on each side, allow more than 0.64 m between collision faces. With 0.01 m padding on each jamb, the original opening needs more than 0.66 m. Equality leaves no extra room. Count padding only once. Width alone cannot tell you whether the player clears the ceiling or can turn.

Use **Cancel and Return to Basic**, reopen **Advanced Preview**, increase padding and generate again. Compare the gap. Repeat with zero padding before applying. If one jamb still intrudes, select its **Part** number, unlock it if necessary, adjust **Center (m)** or box **Size (m)**, turn on **Lock part** and recheck wall coverage. Preserve a copy of the scene before refitting. After any mesh change, preview again and compare your manual parts with the copy before replacing anything.

## Check the landing

In another new scene run these lines, then select the baked mesh.

```text
blockout add stairs l 1 3 2 8
blockout bake
```

Choose **Stairs** in the advanced controls. Use the same player dimensions. Generate the preview and choose **Collision**. Inspect the side profile of both flights, then look down on the quarter turn. Each flight rises 1.5 m in eight steps, about 0.188 m per step. Check your player's step height for individual treads or slope limit for a continuous ramp. Watch for a lip at the first tread, a gap at the landing or a shape cutting across the inside corner.

## Check the result in motion

These commands create geometry. To test movement you also need a controllable player with collision and a supported physics runtime. Match its capsule, step and slope settings across tests. Provide level approach ground at the foot of the stairs and under the crate. Align the top of the ground with the bottom of the object. Place the player on that ground or inside the first room. In Play, walk around the crate and into a face, cross the doorway in both directions, then climb, turn and descend the stairs in their respective scenes. Check that walls stop you and open routes stay passable. Repeat after reopening.

If you only have the Scene camera, a clearance prediction or a build without Jolt, record the physics test as unverified. Camera flight can pass straight through collision. A Quest cost preset also needs testing on the target headset.

## Repair a fit

| What you see | What to do |
|---|---|
| Single Collider kept. Remove it first. | Keep the original. Work on a duplicate and remove its single Collider only if you want to replace it. |
| Check openings. Reduce padding if blocked. | Reduce padding and preview again. Inspect narrow openings from both sides. |
| Sampled fit. Inspect thin walls and gaps. | Check thin walls for holes and empty space for excess collision. Zero missed samples can still hide a blocked door. |
| The object needs more parts | Increase the part limit up to 64 if the scene budget allows. Otherwise split the mesh into simpler closed pieces and check their seams. |
| Check saved compounds and scene budget. | Check existing sets for errors. Simplify collision across the scene to reduce total parts and simulation cost. Raising one object's limit can make this worse. |
| Cannot safely refit this saved set. Use its original tools. | Keep the saved version and its manual parts. Revisit the basic controls for a basic fit. Experiment with a separate copy. |
| Inputs changed. Preview again. / Stale preview. Generate again. | Wait for modifiers to finish, reselect the mesh and request a fresh fit. Even an automatic refit needs review before applying. |
| No active fit | Check that the component is enabled and refit. A rendered static mesh may still collide as triangles in Play. That can mask missing compound parts. |
| Player passes through a visible part | Check trigger state and whether the player and object layers interact. Inspect the applied set and the receiving engine's collision display. |
| Unknown clearance or disagreement with Play | Check headroom, thresholds, avatar size and the whole approach. Keep the route unverified until you can reproduce the result. |

## Take the scene to an engine

**File export.** Match the fit's modifier settings, including **Apply Modifiers** for evaluated geometry. Choose OBJ, FBX, GLB or glTF. Give the mesh a unique name using letters A to Z, digits and underscores. Use the Console export option `colliders=unity`, `colliders=godot` or `colliders=unreal`. Use a static mesh without triggers, custom physics materials or custom collision filters. Moving or deforming sets can produce **Collider export cancelled.** Check any reported object and part IDs before retrying. Resolve stale geometry, duplicate names or unsupported properties in a copy. Named meshes can approximate curves. Check the imported collision separately from the render mesh.

**Live Link.** The table describes the intended capabilities of compatible version 2 bridges. Check your connected version. A queued update has no receiver acknowledgement. An older bridge may handle basic compounds only. Unsupported sets can leave the object without generated collision.

| Receiver | Static collision | Limits to check |
|---|---|---|
| Unity | Primitives, hulls and triggers, including mixed sets | Match layer numbers, compatible masks and physics material asset IDs. No moving sets. |
| Godot 4 | Primitives, hulls and triggers, including mixed sets | Use reciprocal filters and map PhysicsMaterial resources in `blendity/physics_materials`. A zero mask clears the layer. No moving sets. |
| Unreal | Static primitives and hulls, solid or trigger per owner | Keep trigger state uniform. Check layer 0 (WorldStatic), 1 (WorldDynamic) or 2 (Pawn). No mixed sets, material transfer or moving sets. |
| Blender | Metadata only | Inspect the stored `blendity_collider` data. No playable collision from this bridge. |

In a scratch receiver scene, compare shape count, position, orientation and size. Change one part, apply and reconnect. Check for duplicates. On the test copy, return to basic controls and choose **Remove Compound...** then **Confirm Remove Compound** and verify that generated shapes disappear and hand-authored children remain. Repeat the movement checks on each playable target. Record the build, bridge version, warning text and first point of disagreement.
