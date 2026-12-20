# 0196: Compound collider ownership and fitting

- **Status:** accepted through the approved 0871 plan
- **Date:** 2026-12-20
- **Requirements:** R-01, R-02, R-03, R-08

## Context
The existing Collider specifies one primitive or mesh. Its bounding box closes the passage in a doorway. Engines and the editor need the same local geometry and stable identifiers without introducing generated scene objects or changing the legacy single-collider message.

## Decision
Keep a separate optional component on the source object. Each part has a positive local ID scoped by the owning object, a local center, a proper rotation and full box dimensions or radius and total capsule height. The capsule axis is local Y. Save versioned, bounded primitive data and an evaluated-geometry fingerprint. World transforms are applied once by consumers. Preserve a legacy Collider and reject competing generation. A manual adjustment belongs to its part until explicit removal. Never recycle its ID for a different automatic part on a refit.

Prepare a detached preview from evaluated object space. Validate source and ownership again before one undoable installation. Whole-set replacement is atomic. An exhausted part budget refuses the result rather than covering free space. Show estimated coverage and limitations. On invalid, stale or unsupported geometry, do not send or use old generated parts. The ordinary static mesh fallback remains available. Runtime adaptation to dynamic rigid bodies is outside this decision.

Use the shared read interface for native Play, wire display and 0868. A bridge must distinguish unavailable or removed sets from successful snapshots and clear only generated parts under the correct owner. Do not reinterpret existing single messages.

## Consequences
A geometry change requires explicit refitting. Personal edits that no longer map safely require an explicit choice. Unsupported transforms or geometry may keep triangle collision. Generated primitive cost, preview limits and Play coverage need separate tests. See task 0871 and the existing single shape implementation in src/scene/colliders.cpp and src/scene/physics_jolt.cpp.
