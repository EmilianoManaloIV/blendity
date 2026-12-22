# 0912 Offset Face

- **Status:** in review
- **Authorization:** Owner requested all three Plasticity-style face operations in addition to the 32 approved 1.2.2 tasks.
- **Requirements:** R-03, Q-01, Q-02, Q-03, Q-04
- **Implementation:** Geometry worker and Hub editor integration
- **PR:** pending Hub integration

## Goal and acceptance criteria

Offset a planar selected N-gon or connected flat patch by signed distance while keeping neighboring planar walls on their original planes. Solve shared corners on tapered solids. Keep topology and attributes. Reject singular constraints, collapse, inversion and crossing. Preserve existing Push/Pull and extrusion. Test a tapered pentagon in both directions, split cap, invalid inputs and refusal.

## Scope and likely files

Worker owns src/scene/face_offset.cpp and src/scene/face_offset.h in the meshops namespace with this interface.

```cpp
bool offset_face(Mesh &m, const std::vector<uint8_t> &selection, float distance, std::string *error);
```

Hub integrates the Edit Mode command and menu in scene_view.cpp after 0886. Use native mesh data and existing undo and redo paths. No file format changes.

## Risks and tests

On failure return false with a clear reason and leave mesh and selection unchanged. Test scale, degenerate input, invalid selections, repeated invocation and Undo. Run focused modeling and editor checks on both Windows builds and Linux and compare affected Push/Pull cases. Keep safeguards and paused reviews in place.

## Documentation and outcome

In Edit Mode select one flat patch and use Offset Face. A positive distance follows the face normal in mesh coordinates. A negative distance goes back along it. On a tapered solid the cap changes size as the corners follow the wall intersections. Select split caps in full. A free patch translates without creating walls.

The kernel in `src/scene/face_offset.cpp` uses the two-plane slide from `src/scene/mesh_tools.cpp` (Push/Pull leaning neighbours) and checks the proposed float positions before committing. `safe_polygon` checks turns and edge direction. `separate` checks moving edges and `outside` tests stationary faces against sweep projections. Conservative tests can refuse close clearances, concavities and large moves even without actual contact.

Use a consistently wound cap with a complete ring of convex planar walls, one per boundary edge. Adjacent walls must share the edge leaving the cap. Partial rings, coplanar wall junctions, loose edges, over 4096 selected unique edges and walls over 1024 corners are unsupported. Numeric limits apply relative to the patch extent and coordinate precision. Use a smaller distance if the move reaches another face or a wall end.

Offset Face supports signed local input, live preview, Escape, Enter and Adjust Last. Generic final translation is disabled to preserve the wall constraints.

Independent review and 834 combined modeling checks for 0912 through 0914 passed on full and reduced Windows and reduced Linux. Use BLENDITY_TEST_FILTER=091 with --group modeling. The 44 Push/Pull checks also passed on each configuration. Joined stress and release verification remain open.
