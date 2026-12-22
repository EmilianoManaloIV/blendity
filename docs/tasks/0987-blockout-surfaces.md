# 0987 Blockout surface assignments

**Status** In review
**Authorization** Owner requested persistent scale and materials for blockout components, walls and individual faces, and adjustable transitions.
**Requirements** B-03, B-05, Q-06. ADR 0206, 0128, 0129 and 0138.

## Scope

Preserve the existing project material fields. Add per-piece and class UV scales, sparse side assignments with independent scale and material inheritance, and transition width metadata. Keep opposite room surfaces distinct, remap outline walls when splitting edges and retain the authored assignments on scene round trips and asset moves. Invalidate the snapshot and respect surface boundaries on planar joins. Pass the result to the transition implementation. Hub owns interaction, part UI and joined checks.

## Verification

Exercise side eligibility, inheritance, independent class and face UVs, canonical serialization, retargeting, split walls, and distinct materials on touching coplanar pieces. Run Blockout regressions and joined native validation through Hub. Roll back with the dependent editor and transition rounds.

## File ownership

| Work | Files |
| --- | --- |
| Kernel and snapshot | src/scene/blockout.h, blockout.cpp, blockout_internal.h, blockout_faces.cpp, blockout_object.h and blockout_object.cpp |
| Project rename | src/editor/project_window.cpp |
| Regression coverage | tests/test_blockout_parts.cpp |
| Decisions and changes | ADR 0206 and changelog fragment 0987 |

The Hub owns the editor controls for selected faces. The transition worker owns blockout_transitions.h and its implementation.

Review added a same-count restore regression. A serializing reader replacing an existing list now applies changes after reading all rows, so a side change cannot reorder an unread row.
