# 0913 Select Surface

- **Status:** in review
- **Authorization:** Owner requested all three Plasticity-style face operations in addition to the 32 approved 1.2.2 tasks.
- **Requirements:** R-03, Q-01, Q-02, Q-03, Q-04
- **Implementation:** Geometry worker and Hub editor integration
- **PR:** pending Hub integration

## Goal and acceptance criteria

Select an edge-connected planar region from selected seed faces including triangulated faces. Use a fixed seed plane and scale-aware tolerance. Stop at real bends, nonmanifold edges and disconnected islands. Preserve internal edges, material assignments, seams and UVs. Test split faces, a shallow curved strip, separated islands and opposite winding. Reuse existing Select Coplanar where correct.

## Scope and likely files

Worker owns src/scene/face_surface.cpp and src/scene/face_surface.h in the meshops namespace with this interface.

```cpp
bool select_surface(const Mesh &m, std::vector<uint8_t> &selection, std::string *error);
```

Hub integrates the Edit Mode command and menu in scene_view.cpp after 0886. Use native mesh data and existing undo and redo paths. No file format changes.

## Risks and tests

On failure return false with a clear reason and leave mesh and selection unchanged. Test scale, degenerate input, invalid selections, repeated invocation and Undo. Run focused modeling and editor checks on both Windows builds and Linux and compare affected Push/Pull cases. Keep safeguards and paused reviews in place.

## Documentation and outcome

In Face mode use Select Surface or `editop select_surface`. It expands each
seed across consistently wound manifold edges, even across material slots.
Select Coplanar retains its global behavior. N-gon display settings are unchanged.
Each seed holds its own plane and scale throughout traversal. The tests include
overlapping floods on a shallow strip, disjoint islands, nonmanifold barriers,
invalid seeds, authored attributes and Delete followed by Undo.

Independent review passed after correcting multi-seed traversal. The combined
0912–0914 checks passed on full and reduced Windows and reduced Linux.
Joined stress and final release verification remain open.
