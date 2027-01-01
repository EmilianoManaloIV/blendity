# 1484: Extract reference geometry

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task R2 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Extract reference geometry as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for R2 is the behavior below. Dependencies include R1.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/scene/reference_geometry.h and .cpp, tests/test_reference_geometry.cpp and the matching fragment. Hub owns registration, native adapters and renderer integration.

## Acceptance criteria
1. Preserve evaluated shape and world transform for nested prefabs. Use neutral shading. No materials, scripts, triggers, lights or other components enter the copy.
2. Preserve existing project data and unaffected behavior. Return a fresh MeshPtr with no material slots or appearance attributes and retain the R1 placement including shear and reflections.
3. Read column-major world, flat evaluated local positions and zero-based triangles from each adapter row. Reject missing or malformed geometry and mismatched transforms atomically. No scene mutation on failure.

## Tests and checks to run
Use tests_reference_geometry with an R1 native placement, a reflected and sheared matrix, multiple triangles, unrelated component fields, repeated extraction and invalid arrays. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1484-r2-extract-reference-geometry.md

## Outcome
Implemented read_world and extract in src/scene/reference_geometry.cpp and added tests_reference_geometry. Static contract and fragment checks passed. Hub must join C2 and R1, register the source and tests, connect adapter intake and R4 neutral rendering, and run Windows and Linux reference_geometry and editor groups plus editor stress. Native evaluated mesh and viewport fidelity remain unverified.
