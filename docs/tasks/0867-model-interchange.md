# 0867: Model interchange conventions and loss warnings

- **Status:** in review
- **Authorization:** owner-approved studio plan via Hub, base 0af31dcc
- **Requirements:** [R-06](../requirements.md)
- **Decisions:** [ADR 0194](../decisions/0194-model-interchange.md), ADR 0123 and 0134
- **Implementation:** assigned implementer
- **PR:** [#548](https://github.com/EmilianoManaloIV/blendity/pull/548)

## Goal
Predict which features a model export will preserve. Catch axis, scale and appearance changes with a small asymmetric reference.

## Scope
- Include FBX, glTF, GLB, OBJ and text USD. Exercise seams, hard shading, named slots, joints and a keyed sample where supported.
- Exclude new codecs, native scene serialization, editor installations and unsupported feature promises.

## Likely files
- [Writers](../../src/scene/export.cpp), [reader](../../src/scene/import.cpp), [format readers](../../src/scene/import_formats.cpp), Export panel and tests/test_assets.cpp

## Acceptance criteria
1. Record axes, units, numeric comparisons and known reductions per destination.
2. Verify representative files through their actual writers and readers. Distinguish internal checks from external DCC results.
3. Show format-specific tradeoffs before export. Address confirmed mismatches at their owning boundary.

## Tests and checks to run
- Hub runs BLENDITY_TEST_FILTER=0867, assets and editor groups on Windows and Linux, editor stress, affected exchange fixtures and full CI.
- Record external reader version and settings separately when available. Check source inventory, HCI and fragment applicability.

## Risks and edge cases
- Repeated conversion, negative winding, flattened transforms, numeric precision, split vertices and coincident corners. Avoid global reinterpretation of untagged assets.

## Documentation to update
- ADR 0194, project guide and changelog.d/0867-model-interchange.md.

## Outcome
Source reviewed independently. Build and runtime evidence pending Hub verification. No external application was run here.

The [0867 asset tests](../../tests/test_assets.cpp) write actual files in the test directory. The first fixture is a 2 by 1.5 by 0.75 metre wedge at signed coordinates with a right angle, distinct corner UVs and named Copper and Chalk slots. Test Y up at scale 1 across the five formats, then OBJ and text USD Z up at scale 2. Check an independent raw OBJ vertex, two face normals, world corners, seam UVs, slot names, roughness and metallic outside FBX, and an adjacent texture with spaces in its filename for OBJ. The second fixture checks OBJ material suffix collisions and the unnamed fallback. The third reuses the two-joint Bend fixture at 24 fps for FBX, GLB and separate glTF. Compare joint parentage and rest positions, weight sums, the end rotation magnitude within half a degree, final shape weight and elapsed clip time against [ADR 0194](../decisions/0194-model-interchange.md).

The [OBJ reader](../../src/scene/import.cpp) recognizes only the writer's exact first-line Z-up tag and keeps earlier smooth flags across state changes. The [USD reader](../../src/scene/import_formats.cpp) removes an unused unbound slot when subsets cover all faces. The [writer](../../src/scene/export.cpp) allocates unique OBJ material names, including generated suffixes and the fallback. The [panel](../../src/editor/panels.cpp) summarizes format losses after changing defaults. See [target guidance](../guides/projects.md#choosing-a-model-export).

These are local writer/reader checks. Winding and geometric normals do not prove full custom normal fidelity. The clip check samples the local [animation importer](../../src/scene/import_anim.cpp), not arbitrary tracks or interpolation. No external Blender, Unity, Unreal or Godot compatibility result follows from these tests. For a separate receiver check, record application version and import options, load the files together with their sidecars, check the wedge dimensions and signed orientation, inspect the two slots and seam, and measure Root to Child and the keyed turn at 2/24 s. Record any conversion settings used.

## Independent reopen in Blender 5.2.2

A separate factory-startup Blender process imported the ten files written by the dependency-free Windows tests at d78d0ee7 (179 checks, zero failures). The seven wedge imports used the native FBX, glTF, OBJ and USD readers. Set OBJ forward to -Z with Y up, or +Y with Z up. Both OBJ files resolved the adjacent grain test.png. Blender read the same 1 by 1 image with RGBA bytes 128, 64, 32 and 255.

- The five unit-scale files agreed on four world corners. Blender bounds were X [-2.25, -0.25], Y [-1.5, -0.75] and Z [-0.5, 1]. The two Z-up files doubled these coordinates. The triangle normals were -Y and +Z. All seven imports matched on the six world-corner and UV pairs after scale normalization, including the split edge.
- Copper and Chalk retained roughness 0.25 and 0.75. Copper metallic was 0.875 except in FBX, where Blender read 0. Check the target shader after transfer.
- For glTF and GLB, turn off Guess Original Bind Pose. With the default import settings, the displayed rest heads had an additional -0.5 m offset. With it off, all three rig imports agreed on Root at Z -0.5 and Child at 0. FBX used eight vertices and glTF split them into 24. Each carried one unit weight. The evaluated mesh had the same eight unique world positions at rest, 45 degrees and 90 degrees across formats. At 24 fps, FBX used frames 1 to 3 and glTF used 0 to 2.

This covers the supplied fixtures in one external reader. Other importers, custom normals and arbitrary interpolation remain separate checks.
