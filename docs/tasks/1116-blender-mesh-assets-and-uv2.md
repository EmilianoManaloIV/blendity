# 1116: Blender mesh assets and UV2

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 plan, 1063–1142
- **Requirements:** R-05 shading, R-06 glTF, R-11 lightmaps, Q-03 through Q-06 tests, bounded update and reversibility. R-10 camera filters unaffected.
- **Decisions:** ADR 0055, 0086, 0123, 0134
- **Implementation:** 1116 Blender worker
- **PR:** Hub

## Goal
Read lightmap coordinates on exact triangle corners without disturbing linked or rigged meshes.

## Scope
Decode GLB and supply Blender mesh helpers. Dispatcher, identity negotiation, baking and sender belong to adjacent rounds.

## Likely files
bridges/blender/blendity_livelink/{glb,mesh_assets}.py and tools/ll125/tests/1116/.

## Acceptance criteria
1. Mirrored UV islands, seams and skipped degenerate triangles align with split normals and slots.
2. Preserve legacy meshes, weights, morph deltas and bind matrices. Reject partial or corrupt second channels before mutation.
3. Preserve shared data and local edits through replay and offline reopen.

## Tests and checks to run
CPU Python GLB fixtures and mesh doubles. Hub runs Blender scratch save/reopen, Edit Mode, undo, connected peers, editor and CI checks and responsiveness stress.

## Risks and edge cases
Avoid double V inversion, writes through shared datablocks, and topology guesses. Keep work on mesh arrival only.

## Documentation to update
changelog.d/1116-blender-mesh-assets-and-uv2.md

## Outcome
On approved base 439a18a3, standalone Blender Python with NumPy passed all four
test cases in tools/ll125/tests/1116/test_mesh_assets.py. Independent CPU testing
exposed added shape keys being replaced on changed input. The new rig signature
also covers point edits. Review identified separate deform and material writes.
1115 added the guards in apply.py and the reviewer confirmed those fixes.
Material duplicates can retain the same source key, so the final regression
also checks the Blender name as a conflict hint. Renames can conservatively
hold a later replacement. Linked data stays in place on conflict.

Hub must run tools/ll125/tests/1116/blender_reopen.py twice on joined 1115
and 1116 with factory startup and write then read on the same new scratch
file. Check real sender, rig smoke, undo and timing separately. This receiver
does not infer UV2 from TEXCOORD_0 or instantiate a new wire asset protocol.
Shared instances are retained, with changes to shared data skipped. No merge
of arbitrary local geometry edits with a different incoming topology.
