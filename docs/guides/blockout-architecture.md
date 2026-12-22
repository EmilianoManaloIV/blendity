# Fit stairs and adjust architectural pieces

Choose **GameObject > Blockout > Architecture** or choose a preset in
**Modeling Tools > Create > Blockout > Architecture** and click **Add**.
Use **Adjust Last Operation** immediately after adding it or select the
piece later to edit its Inspector. Dimensions are in metres.

## Fit two flights to different walls

Add **Stairs L** and set **Total Height** to the floor-to-floor rise.
Each flight climbs half that height in the chosen number of **Steps**.
**Turn Left** sends the upper flight toward local -X. The default is +X.
The first flight always climbs along local +Z.

Select the stair in Object Mode with the Move tool. Orbit to a three-quarter
view if a handle points straight at you. Pull a blue square and release to
make one undoable change.

| Square | What changes | Console handle |
| --- | --- | --- |
| At the end of the first flight | Lower run (**Length**) | `+z` |
| At the middle of the last tread's end | **Second Run** | `upper` |
| Halfway along the first flight's outer edge | **Flight Width** on both sides of the centre line | `width` |
| At the far corner of the final tread | **Total Height** | `top` |
| On the landing where the upper flight starts | **Landing Extra** along the turn | `landing` |

A zero **Second Run** follows **Length**, including in older scenes.
Dragging either run separates the lengths. Set **Second Run** to zero to
link them again. **Landing Extra** adds to a square landing one flight
width across. Increasing it moves the entire upper flight sideways.

For a left turn with a 2 m lower run, 3 m upper run and 1.5 m landing
along the turn, enter these commands one at a time.

```text
blockout add stairs l 1 3 2 8 3 0.5 1
blockout handle upper 0.25
blockout set turnleft off
```

The last two lines lengthen the upper flight by 25 cm and turn it right.
The add arguments are width, total height, length, steps per flight,
second run, landing extra and turn left (1 for left, 0 for right).
Use `blockout set` with `flightwidth`, `totalheight`, `length`, `steps`,
`secondrun`, `landingextra`, `turnleft` or `fill` to change one value.

## Cover a walkway

**Portico** supports a continuous roof on two rows of posts. **Pergola**
spans four posts with two beams and open rafters. Drag the side and end
squares for length and depth, and the top square for overall height.
The console arguments follow the order in this table.

| Field | Console key | Effect |
| --- | --- | --- |
| Length | `length` | Outside size along X |
| Height | `height` | Ground to roof or rafter top |
| Depth | `depth` | Outside size along Z |
| Post Size | `postsize` | Side of a square support |
| Thickness | `thickness` | Roof thickness or square rafter size and beam height |
| Count | `count` | Posts per row or total rafters, from 2 to 64 |

```text
blockout add portico 6 3 3 0.3 0.2 4
blockout add pergola 6 3 3 0.3 0.2 9
```

Try each separately at the same location. Leave clear gaps between
neighbouring members. For example, 32 rafters at 20 cm each need more
than 6.4 m of length. If the piece cannot fit, check Blockout status,
increase the dimensions or reduce the count or thickness. In Field
mode, reduce Field Cell for thin members. Keep each dimension at or
below 200 m.

## Adjust the other pieces

Select a piece in the Scene with a transform tool active. Hover a square for its dimension. Drag it, hold Ctrl to bypass snapping, or type a precise value in the Inspector. Undo restores the entire gesture. Turn the camera if a handle points straight at you.

- On U stairs, drag the lower run, upper return, width, height and landing independently. Landing Extra adds depth beyond the turn. Turn Left switches the return side. A Second Run of zero links both lengths until you drag either run. Try `blockout add stairs u 1 3 2 8 3 0.5 1` for a mirrored three-metre return.
- On columns and pilasters, adjust the plinth and capital width and height. On beams use both ends, sides and the top. On porticos and pergolas resize the posts and roof members.
- On arcades resize the clear span, column width, arch rise and ring. On roofs adjust the eaves and thickness. On railings change the maximum spacing, posts and rails. Outlined railings use the first segment for sizing. Corner newels follow rail size.
- Use the inner radius on arches and spiral stairs. Resize door and window depth and the frames of styles that have them. Rooms add shell controls. An open top has no ceiling handle and a sphere has one wall thickness.
- Boxes, wedges and straight stairs retain their six face handles. Cylinders use caps and radius. Edit outlines by dragging or inserting corners. Use the object's transform or source mesh for a referenced mesh. Counts, angles and styles stay in the Inspector.

For exact console edits use `blockout handle upper 0.25`, `blockout handle postsize 0.02` or `blockout handle framewidth 0.01` on the matching piece. These distances move handles. Symmetric widths change on both sides.

## Paint a wall or face

Click a room wall in the Scene and open **Inspector > Face Material**. Check the selected side or choose another from the list. **Wall -X** and **Outside Wall -X** can have different finishes. Choose a project material and set **Metres per tile** to 2 for a two-metre repeat. Zero inherits the scale. **Reset This Face** restores all inherited settings on that side.

For touching coplanar surfaces, choose **Blend materials** and set the reach on each side in metres. A reach of 0.1 m gives a 20 cm transition across the join. **Sharp seam** forces a hard boundary. These controls leave the geometry intact. Use compatible opaque materials with matching lighting modes. The native preview uses CPU rendering for active transitions. Baked and exported meshes keep separate material slots with sharp boundaries.

For a selected box room, `blockout set face 0 Brick 2 0.1` edits the inside -X wall. Sides 0 through 5 are -X, +X, floor, ceiling, -Z and +Z. Add 65536 for the exterior. Use `blockout set face 0 none 0 -1` to reset that face.
