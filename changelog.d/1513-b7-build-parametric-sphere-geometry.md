## 2026-12-28 (round 1513): Cut spheres for Blockout solids and rooms

**Asked:** Make domes and bowls with adjustable height, thickness and openings.

**Added (task 1513, ADRs 0128 and 0129)**
- A sphere can retain an arc from either pole. Its height follows the arc unless a height is set. A room can have an open rim, a flat floor under a dome or a ceiling over a bowl. A polar aperture and the existing window cutters can open the shell.
- Default spheres keep their original primitive. Custom solids use the mesh operand path, which does not support Blend. Rooms use closed air and shell operands with the room's existing wall policy.

**Checked:** Added geometry and kernel tests in test_blockout_sphere. Native suites and Blockout stress await the Hub's joined run.

<!-- README -->
replace: stairs, arches and columns;
with: stairs, arches, columns and cut spheres with open or closed rims;

<!-- docs/USABILITY.md -->
after: | Laying out rooms meant a box and a slightly smaller hollow
| A sphere room could only follow a full sphere. (round 1513) | A cut can leave a dome with a floor, a bowl with a ceiling or an open rim. |

<!-- docs/ARCHITECTURE.md -->
after: | Shapes | `Shape::Wedge`
| Cut spheres | `scene/blockout_sphere.cpp`, `blockout_sphere_geometry` | The snapshot reuses a closed mesh for a solid or a RoomStack with separate air and shell operands for a room. A cut shares a plane on both operands unless a slab extends the shell. |
