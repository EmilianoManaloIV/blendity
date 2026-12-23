# 1108: Godot mesh assets and UV2

- **Status:** in review
- **Authorization:** owner approved 1.2.5, Hub brief 1108 on 439a18a3
- **Requirements:** R-05, R-06, R-11, Q-03 through Q-06 (docs/requirements.md). R-10 camera filters unaffected.
- **Decisions:** ADR 0123 for documentation. Existing mesh protocol (docs/LIVELINK.md).
- **Implementation:** assigned Godot worker
- **PR:** Hub integration

## Goal
Keep lightmap coordinates and tangent handedness on imported meshes, preserving shared geometry and independently owned scene data offline.

## Scope
Decode Live Link GLB optional channels and expose a receiver-scoped resource cache. No wire changes, scene rewrites, project IO, renderer changes or bake policy. Dispatcher wiring belongs to 1107.

## Likely files
bridges/godot/addons/blendity_livelink/link_glb.gd and mesh_assets.gd with UID, tools/ll125/tests/1108/.

## Acceptance criteria
1. Mirrored split corners keep independent UV0, UV2 rectangles and tangent signs in clockwise surfaces. Absent channels remain optional. Reject malformed optional channels before replacement.
2. Identical static payloads within a receiver can share an ArrayMesh. Changed geometry and animated resources stay independent. No shared node state, material overrides, collider, skeleton or LOD ownership changes.
3. Deformation retains UV2 and split corners. Failed updates leave prior valid geometry intact. Packed scene save and reload preserves resources and references, including in export.

## Tests and checks to run
Independent Godot fixture in isolated project under Hub slot, malformed and old payloads, scene roundtrip, joined live and offline exports per C:/blab/p125/checks.md. Local CPU checks and fragment validation. Native stress and platform CI belong to Hub.

## Risks and edge cases
Avoid double flipping V or signs on mirrors. Keep cache references weak and scoped. No per-frame scans or new undo operations.

## Documentation to update
changelog.d/1108-godot-mesh-assets-and-uv2.md

## Outcome
Implemented both direct acquisition and the staged 1107 callback. Surface data follows src/scene/export.cpp (2011–2058) and docs/LIVELINK.md (407). The sender flips V before encoding. Tangent signs are retained only when supplied. The cache uses a digest of the entire GLB, independent of scene and binding identifiers, and keeps weak references per applier. Staged reuse saves retained geometry but still builds a temporary mesh.

Independent test-engineer supplied tools/ll125/tests/1108 and identified nonfinite pose acceptance, corrected before review. CPU inspection verified accessor bounds and attribute counts in all ten GLBs in tests/fixtures/livelink_stream.bin and checked package inventory via tools/package_bridges.py files_under. Fragment check passed. No engine slot allocated. Hub must run the isolated fixture per test.gd, existing Godot smoke, joined mirrored chart and skin checks, export and offline launches. Review and joined evidence tracked in C:/blab/p125/returns/1108.md.

Reviewer requested integer validation for float _VERT values, a true mirrored UV fixture and tangent direction updates when deformation rotates the surface. The decoder rejects fractional and out-of-range source IDs. Deforms project per-corner UV derivatives into the new tangent plane, retaining handedness and falling back to a projected axis on collapsed UVs. No new tangent source is synthesized for legacy GLB input.
