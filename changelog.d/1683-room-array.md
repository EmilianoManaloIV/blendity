## 2026-12-31 (round 1683): Repeat the fittings in an array of rooms

**Fixed** A room Array cut openings in every copy but put the fittings only in the first room. Leading offset Arrays and upright Y radial arrays on an unbaked Blockout now use the shell spacing to place generated leaves, frames and glass. Each opening keeps its own repeats. The existing 256 placement guard applies to the product. A preceding deformation or tilted radial placement cannot be represented by the upright opening controls. Repetition stops there. The viewport and render switches move together for fitted room Arrays. Shrinking the array keeps props parented to retiring frames at their world position.

**Checked** A mouse-driven three-room example went from one set of fittings to three. Changing Count to two removed one set and Undo restored it. The 1683 tests exercise spacing, ownership, materials, fit length, radial rotation, Bake, Undo and reopen. The opening modifier sweep built 84/84 with zero problems or newly overlapping faces. Bevel, Mirror and Subdivision matched the reference after dragging.

<!-- README -->
after:   Bend individual Blockout pieces along a path with the Curve modifier.
  Start a Blockout stack with Array to repeat the room with its door leaves and window fittings.

<!-- docs/USABILITY.md -->
append:
| Repeated rooms showed empty cuts instead of their door and window parts. (round 1683) | Fixed | Leading room Arrays also place the generated opening parts. |
