# 0995 Shared object meshes, custom normals and transform edge cases

- **Status** In review
- **Authority** The owner requested common modeling and engine workflow failure cases. The Hub assigned duplicate asset sharing, modifiers, mirrored, uneven and zero scales, Undo and reload.
- **Requirements** R-02, Q-05
- **Decisions** ADR 0003, ADR 0022

## Scope

A duplicate may share the source mesh until a write. Applying transforms must detach the target without altering its sibling. Preserve the world-space position, winding, custom shading normal and shape offsets under a rotated, mirrored, nonuniform transform. A zero or nonfinite local scale from existing data must not collapse a mesh when Reset XForm runs. Replacing a material slot or applying a modifier on the copy must not alter the source.

## Evidence before the change

Editor::mesh_op in src/editor/editor.cpp transformed positions and shape offsets and reversed mirrored loops but left Mesh::custom_normals unchanged. Mesh::corner_normals reads those values ahead of geometry-derived normals. A zero scale was refused by transform_command but could already be present on an object. Reset XForm multiplied vertices by zero, then replaced the scale with one.

## Tests

Register focused cases in the modeling suite. Exercise duplicate, edit, Apply Modifiers, material reassignment, transform, rejection, Undo, Redo and scene IO. Verify the transform operation in an isolated fixture and syntax-check changed files. The Hub owns joined editor, stress, CI and release checks.

Isolated Linux kernel run passed 51 checks. C++17 syntax checks passed for the editor and the new test file. Joined editor execution is pending.

## Undo snapshot follow-up

Joined Windows checks at b9f485a9 reported three failures on the world normal after mirrored Reset XForm. The operator transforms the per-vertex data correctly, then commit_undo mistakes reversed face winding for vertex renumbering and transfers old values by position. Keep the operator's normals and shape offsets through the snapshot only when they fit the transformed result. Retain the transfer path for genuine topology changes. Check world offsets alongside the original normal assertions.
