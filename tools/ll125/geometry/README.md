# Receiver object comparison

Run from the repository root with Python 3.

    py -3 -B tools/ll125/geometry/accept.py --fixture
    py -3 -B tools/ll125/geometry/accept.py observed.json
    py -3 -B -m unittest discover -s tools/ll125/geometry

The first command prints the expected states and array layout. Independently collect
observations in each isolated receiver project. The second command reads one UTF-8
JSON object with exactly three fields. Use engine (Unity, Unreal, Godot or Blender),
revision (full lowercase joined Git SHA) and states (the four measured objects).
Exit 0 means matching data, 1 means mismatch and 2 means input error. Numeric
absolute tolerance is 0.00001 for normalized object data. Use uncompressed float
attributes for this control. Rendered pixels require separate visual gates.

## Reproduce the source

1. Build a unit XY quad using the emitted panel positions and triangle order.
   Split loops at the diagonal with the listed UV0 and custom UV2 corners.
   Use a 64 square chart target with two texels of padding. Use face slots
   paint and trim. Instance as a and b with the supplied world transforms.
   Override b slot 1 locally with a distinct material of roughness .75. Record its effective roughness at every stage. Identify resources by
   actual binding and stable ID, including after reload. Record native paths,
   IDs and screenshots separately. Check mesh reference equality within each run.
2. Sample paint with linear constant RGBA bytes (51,102,204,153) selecting
   R occlusion, G roughness, B metallic, A opacity and unit factors. Use
   separate black and white contact masks A and B. Decode effective values
   from the assigned material and textures. For smoothness use one minus its
   normalized value. Record baked-only seams as unsupported for mask readback.
   Use round 1125 calibration controls for the four calibration arrays, including
   nearest UV2 quadrant labels in bottom row first order.
3. Add a separate unit cube rooted at the minimum corner with an X array
   modifier of stride one and count two. Measure local evaluated bounds.
   On another quad use the panel topology for LOD0 and its first triangle for
   LOD1. Use a separate skinned triangle with the listed rest positions,
   identity bind transforms and weights in root, tip order.
4. Capture baseline after application. Interrupt the next update before commit
   and measure interrupted. Reconnect and apply a's slot and world change
   (scale X by two, rotate +90 degrees around Z, translate by 1,2,3).
   Increase array count to three, select LOD1 and move the tip one metre
   along Z. Measure edited, including untouched b. Save, close sender, reopen
   the project, restore the same LOD viewing condition and measure reopened.

## Read the applied objects

Use the editor inspector or an isolated test harness. Save raw reads alongside
the normalized report. Map back to source metres and basis, world matrices as
three rows with translation last, lower-left UVs before atlas transform.
Undo the known import winding conversion on whole corners. Map split vertices by
source correspondence while retaining every loop attribute. Never sort triangle
indices or regenerate missing attributes. Express tangent sign relative to
cross(normal, tangent) after basis and UV conversion.

| Receiver | Measurements |
|---|---|
| Unity | MeshFilter.sharedMesh or SkinnedMeshRenderer.sharedMesh, submesh triangle indices, uv/uv2, normals, tangents, bone weights, baked pose, localToWorldMatrix and renderer sharedMaterials including overrides. |
| Unreal | Bound component static mesh and LOD MeshDescription vertex instances, polygon groups, UV channels 0/1, tangent and binormal sign, effective material overrides, component transform and skeletal component skin buffers. Convert centimetres. |
| Godot | MeshInstance3D mesh surface arrays, active material per surface, global_transform and Skeleton3D pose. Convert the preserved glTF V coordinate once. Read the active mesh after LOD change. |
| Blender | Object data identity, evaluated mesh loop triangles, polygon material_index, object material slots, UVMap and Blendity UV2, loop normals and tangent sign, vertex groups, pose bones and matrix_world. Distinguish computed tangents from transmitted ones in the evidence. |

Leave unavailable measurements absent and retain the failure with the reason.
A streamed pose alone cannot establish retained skin weights. This tool does
no capture or provenance authentication. A copied fixture can pass comparison.
Keep engine version, profile, scene, applied revision, producer commits, native
object evidence, normalization steps and independent review with each report.
See [native probes](NATIVE.md) for staging, invocation and assembly.
