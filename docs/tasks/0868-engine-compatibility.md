# 0868: Preserve compound collision across engine bridges

- **Status:** approved for dispatch
- **Authorization:** owner-approved 1.2.1 implementation matrix
- **Requirements:** R-06, R-08
- **Decisions:** ADR 0196 and existing Live Link protocol
- **Implementation:** hub integration across the bridge and geometry teams
- **PR:** pending

## Goal
Keep openings usable when sending multiple collision primitives to an engine.

## Scope
- In: explicit compound snapshots, stable ownership, replacement and removal, engine export and replay checks.
- Out: automatic installation of engines, inferred physics on legacy clients.

## Likely files
- src/editor/livelink.cpp, scene export helpers, bridges/{unity,godot,unreal,blender}
- tests/test_livelink.cpp, engine replay fixtures

## Acceptance criteria
1. Deliver a doorway twice, edit and remove parts, reconnect. Verify part IDs, dimensions, centers, rotation and no stale children or deletion of manual components.
2. Compare supported export and Live Link routes including transforms, materials and baked lighting after reopen. Identify unavailable engines and metadata-only routes separately.
3. Legacy readers see no single blocking substitute. Stale geometry retires prior parts.

## Tests and checks to run
- Windows and Linux livelink, assets, editor and 0871 geometry groups, bridge replay suites where installed.
- Editor stress in isolated projects.

## Risks and edge cases
Coordinate mirroring, engine units, inactive parts, stale geometry, untrusted messages and older readers.

## Documentation to update
- changelog.d/0868-engine-compatibility.md and engine bridge guides.

## Outcome
Pending. Sources are the round 380 fixtures in tests/test_livelink.cpp, src/editor/livelink.cpp and the ColliderPart contract in src/scene/colliders.h (0871).
