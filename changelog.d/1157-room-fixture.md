## 2026-12-26 (round 1157): A public room for material and geometry checks

**Asked**
A repeatable room with a patterned ceiling, shared wall maps, editable and baked copies, handmade geometry and a stale blank material slot.

**Changed (task 1157)**
A standard-library generator and verifier for a native room scene, public material assets and source texels. The room includes a deletable staircase, a handmade ramp and paired camera views.

**Checked**
Focused Python checks cover deterministic generation, serialized geometry and material records, orientation markers and nonmutating failure cases. Joined editor, rendering and transfer checks are pending.

<!-- tools/README.md -->
after: | `ac123/fixtures.py`
| `artist126/room/a126_room_fixture.py` | Prepare or verify the public [Artist 1.2.6 room](../examples/artist126/README.md). | `py -3 -B tools/artist126/room/a126_room_fixture.py prepare NEW_DIRECTORY`, then `verify DIRECTORY` |
