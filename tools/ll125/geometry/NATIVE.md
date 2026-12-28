# Native probes

Use isolated scratch projects and a Hub editor slot. Build the [control scene](README.md)
in Blendity axes. Name the mesh objects a, b, modifier, lod and skin. Use actual material
names paint, trim, local and accent, one triangle per panel section. Require constant
linear ORM, white base alpha, unit factors, local scalar roughness, identity bind poses
and bones root and tip. Name swapped mesh resources LOD0 and LOD1. Confirm ownership
against stable IDs before accepting any name match.

Create a fresh directory per engine. Capture baseline.json after application,
interrupted.json after cancellation, edited.json after retry and reopened.json in
a fresh process with the sender closed. Call on the editor thread and check that each
file exists. Retain native paths, source mapping, shader settings, session, stage,
applied revision and build digest. The probes never apply edits or generate fixtures.

## Native calls

- Unity. Copy Geometry1138.cs to Assets/Editor before launch. From an editor harness call
  `Geometry1138.Write("D:/scratch/Unity/baseline.json");` or set LL1138_OUT before
  launch and use Tools > Geometry 1138. Use readable meshes and texture copies.
  Unavailable material and LOD values use -1, which fails comparison.
- Unreal. Copy Geometry1138.cpp to Source/BlendityLiveLink/Private in the isolated
  plugin before the Hub editor build. Execute the editor console command
  `Blendity.Geometry1138 D:/scratch/Unreal/baseline.json`. Actor labels select static
  mesh components. Keep mesh descriptions and loaded BGRA8 bulk data. Force a
  component LOD for multi-level assets. Deformed static meshes supply positions only.
- Godot. Copy geometry1138.gd to the project root. From the scene harness call
  `var result = preload("res://geometry1138.gd").capture(get_tree().current_scene, "D:/scratch/Godot/baseline.json")`
  and check result == OK. Use a rendering device for skeleton baking and
  StandardMaterial3D with uncompressed texture images.
- Blender. In the Python console run
  `import runpy; runpy.run_path("D:/blab/p125/j1138/tools/ll125/geometry/probe_blender.py")["run"]("D:/scratch/Blender/baseline.json")`.
  Reads evaluated normals and computed tangents. Direct Principled inputs and simple
  separated linear channels are supported. Other graphs need independent sampling.

## Assemble and compare

From tools/ll125/geometry, supplying the actual joined editor SHA

    py -3 -B native.py D:/scratch/Unity $revision D:/scratch/Unity/observed.json
    py -3 -B accept.py D:/scratch/Unity/observed.json

The first command writes a fresh report and runs the existing comparison. Preserve
stderr and exit status. Native JSON stores row-major 3x4 transforms, triangle corner
arrays in native order and units, and mesh IDs scoped to one stage. Packed pixel checks
cover bindings and data. Rendered shading requires separate verification.

Provide independent measurements for 1125 calibration and seam masks in adjacent
baseline.extra.json etc. Use nested objects keyed by calibration, paint, skin or lod
with only missing fields from the existing schema. Record external provenance.
Never substitute fixture values. The assembler rejects overwrites. Missing channels,
unmeasured masks, unsupported poses or missing calibration remain failures.

When the bridge generates material names, supply one materials.json per
run mapping exact names to source names, for example {"Blendity surface 7":"paint"}.
Derive it from stable assignments before evaluation. Distinct bindings cannot
collapse to one name. Capture Blender while the staged material preview is
active and record that limitation. A staged preview cannot prove persistence.
For the live stream use plural ll125_materials with v and version 1, string
owner and revision and numeric key. Godot requires a slot. Apply after legacy
mesh/material delivery. Record staged versus applied receipts separately.

## Blender receiver regression

Archive bridges/blender and tools/ll125/geometry together. From the archive
root, use an isolated profile and a fresh scratch directory. Run both commands
even when a material comparison fails after saving.

    blender -b --factory-startup --disable-autoexec -t 2 --python-exit-code 1 -P tools/ll125/geometry/blender_receiver.py -- write SCRATCH
    blender -b --factory-startup --disable-autoexec -t 2 --python-exit-code 1 -P tools/ll125/geometry/blender_receiver.py -- read SCRATCH

These calls exercise the actual Applier with controlled GLB input. Compare
panel geometry, transforms, bindings, local override, direct material factors
and the two-joint pose. The bridge names those groups joint_0 and joint_1.
The two independent mesh deliveries test edit isolation. Shared mesh identity
is logged separately because these messages have no shared asset declaration.
This is a receiver regression only. It does not certify live transfer,
interruption, instancing, packed channels, modifiers, LOD or calibration.

Godot 4.7.2 headless ArrayMesh stores the explicit axis-aligned normal and
tangent fixture with residuals up to 0.000045779 on zero XYZ components.
For those Godot components only the verifier permits 0.000046 absolute error.
Keep the raw arrays. Tangent W, nonzero components and other measurements
retain 0.00001. Supply explicit glTF TANGENT data on both primitives. Missing
tangents produced a default direction on this backend, which fails comparison.

## Godot headless teardown regression

Use an isolated scratch project with an empty scene and a fresh output directory.
Copy godot_receiver.gd, geometry1138.gd, the packaged link_glb.gd and mesh_assets.gd
into its root. Use the same two GLBs as the reference capture. panel.glb is
the Blender regression panel without tangents. frames.glb adds explicit unit
X tangents with signs +++--- in the two primitives, with X negative on the
first primitive and positive on the second. Keep the unmodified reference
baseline.json, edited.json, base2.json and edit2.json in a separate directory.

Run from the scratch project with an isolated profile and a Hub slot. Require
exit 0 for each invocation. Capture stdout and stderr together as UTF-8.

    godot --headless --path . --quit-after 20 --script res://godot_receiver.gd -- generated > generated.log 2>&1
    godot --headless --path . --quit-after 20 --script res://godot_receiver.gd -- explicit > explicit.log 2>&1

Then from tools/ll125/geometry run

    py -3 -B check_godot.py SCRATCH REFERENCE

The harness holds active material overrides until both test nodes are freed.
Only the two nodes it created are released. The checker requires clean logs,
mesh sharing within each capture, correct panel values and exact raw equality
across both modes and the reference, excluding only process-local mesh IDs.
This check requires a receiver with generated tangent support. It covers
the native mesh cache and override lifetime, without a live connection or render.
