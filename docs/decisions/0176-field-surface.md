# ADR 0176: Transfer attributes only on proven Field surfaces

- **Status:** accepted for task 0820.
- **Builds on:** ADRs 0128 and 0138, task 0745.

## Context
The 0817 fixture checks the evaluated operand and both final material assignments before detecting lost UVs and paint. At 8546adb4, blockout_mesh.cpp mesh_solid records either face index or material class in face_side. blockout_faces.cpp Maker::emit_regions can join coplanar triangles. The resulting side label alone cannot identify the corners of a merged chart.

## Decision
In blockout.cpp, run_job records whether a completed Field cluster contained exactly one closed Add mesh with zero filled or unresolved cells/places. build publishes its current snapshot index and face range through Faces::field_operands on both fresh and cached assembly. In blockout_object.cpp, collect marks resolved references, and transfer_field_boxes checks that range against the piece and the source rectangle. Material class and source chart identity remain independent. The placed corner coordinates must be exactly representable in float. A two-unit box translated by 0.1f can retain projected UVs when the placed endpoints cannot be represented exactly. For each axis-aligned side require complete rectangular coverage by one quad or two complementary triangles. Compare shared source corners within that side. Transfer a channel only when all its samples define one finite affine mapping and the whole final face lies inside that rectangle. The adjacent sides keep independent corner data. Preserve the existing material decision and projected UV fallback.

## Consequences
A triangulated box can keep an authored mapping after the Field mesher dissolves its diagonal. Intersections, blends, curved surfaces, internal chart discontinuities and unproven numeric matches remain open. Colours are limited to a compatible named render corner layer, with white on unsupplied corners. No geometry or cache keys change.
