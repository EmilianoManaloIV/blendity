# 1513: Build parametric sphere geometry

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task B7 for local implementation
- **Requirements:** B-01, Q-01, Q-03
- **Decisions:** ADR 0128, ADR 0129 (existing kernel and snapshot paths)
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Build parametric sphere geometry as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for B7 is the behavior below. Dependencies include C5.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/scene/blockout_object.h and .cpp (sphere parameters and geometry only), src/scene/blockout_sphere.h and .cpp, tests/test_blockout_sphere.cpp. B8 owns reflection and creation. Hub registers sources and tests.

## Acceptance criteria
1. Test solid and hollow spheres, cut angles, hemispheres, orientation, height, wall thickness and segments. Check inward normals, open rims, floors, ceilings and openings.
2. A cut measures from the selected Y pole. Retain 1 to 180 degrees. A 90-degree cut is a hemisphere. Height zero follows radius, otherwise use the requested retained height. Keep the air centred on the piece.
3. Use closed solids for shell and air. Allow an open cut rim or a floor under a dome, a ceiling above a bowl, and a polar opening. Air clears the interior through the existing room kernel.
4. Preserve the original default sphere path. Repeated snapshots reuse geometry, edits change cache identity, malformed sizes fail cleanly.

## Tests and checks to run
Exercise test_blockout_sphere, blockout, editor and blockout stress in scratch. Verify closed edges, winding, bounds, slab thickness, air clearance, cache invalidation and bad inputs. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1513-b7-build-parametric-sphere-geometry.md

## Outcome
Local candidate on 5e67f8624. BlockoutPiece::to_piece now delegates custom spheres to blockout_sphere_geometry. Default spheres retain the primitive. Solid mesh operands have no Blend support. RoomStack inputs keep air separate from the shell. Existing room_stack_shapes refuses an already expanded RoomStack, so a further piece modifier stack requires Hub assessment outside this task.

Clang C++17 syntax checks on blockout_object.cpp, blockout_sphere.cpp and test_blockout_sphere.cpp passed. git diff --check passed and py -B tools/dev/changelog.py check accepted 471 fragments. Six focused tests await Hub registration and native execution with the blockout and editor groups and Blockout stress. See C:/blab/p127/returns/B7.md for integration details.