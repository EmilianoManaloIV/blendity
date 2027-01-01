## 2026-12-31 (round 1677): Include lights on meshes in Unity bakes

**Fixed** Unity can apply and release an imported bake for a light attached to a mesh. Reopening the scene restores the same direct-light relationship. Preparing a lighting copy resets linked output on that copy while preserving native and locally edited lights.

**Checked** Task 1677 covers shared pages, placement copies, scene reload, an isolated copy and protection for edited or replaced lights.

<!-- README -->
after: lightmaps and probes, Gaussian splats (PLY, SPZ, glTF).
Unity Live Link supports baked lights on meshes and their repeated placements, including cleanup after a source light is removed (round 1677).

<!-- docs/USABILITY.md -->
append:
| A linked light on a mesh could prevent Unity from accepting a bake. (round 1677) | Fixed | Verify the source light and its placements before importing or replacing lighting. |
