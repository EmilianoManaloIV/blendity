# Godot bake and preview checks

Run `py -B tools/ll125/tests/1111/test_atlas.py -v` from the checkout for the CPU checks.
These pin the 1065 example and inspect shader source only.

With a Hub Godot slot, copy the addon and test_bake.gd into a new project with a rendering device.
Import the project, then run `godot --path <scratch> --script res://test_bake.gd -- --stage-export`.
Require exit 0, the pass marker and no script, shader or resource errors. Set preview1111.scn
as main scene. Close the editor, reopen, export and launch twice without Blendity or the editor.
The upper triangle tip should be green and the lower region red. Compare with the lamp at zero
and eight. Expect no change. Record renderer and HDR values before tone mapping. Repeat on
Forward+, Mobile and Compatibility, recording unavailable routes separately.

## Native control

In a separate saved project copy, use a static ArrayMesh with verified UV2 charts and normals,
a static light and one empty LightmapGI under the scene root. Call the addon from an EditorScript.
Pass a facility flag verified for this project and a nonempty revision covering geometry, placement,
materials and lighting. Use `begin(root, gi, available, confirmed, revision, destination, verified)` only on explicit approval.
For pending jobs use the editor Bake Lightmaps command with the exact fresh res://*.lmbake destination.
Pass verified only for stationary transforms without animation tracks and non-overlapping padded charts
confirmed by the upstream validator. Require the same verification for trusted preview manifests. Cancel in the
editor and call `cancel()` to abandon a job. Repeat and complete. Require `finish(current_revision)`
to return native before saving. Reopen and export the staged scene, then check lighting offline.
Changing the revision before finish must reject the result. Preserve existing light data and files.

## Import boundary

Call `decode(page, binding, expected, stop)` on a worker with immutable inputs, trusted per-owner
manifest and thread-safe cancellation callback. On the main thread call
`material_for(node, decoded, current_binding, top_left_uv2)` only after successful decoding.
Use true for top-left GLB UV2, false for original lower-left UV2. Assign the returned material
only on a separate preview copy and discard that copy on invalidation. Never advertise automatic
atlas composition. The shader shows irradiance before albedo, including direct energy only when
already present in the page. It does not compose lightmaps into authored materials.
