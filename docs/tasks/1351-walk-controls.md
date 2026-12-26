# 1351: Isolate the Northlight stair controller from Walker

- **Status:** in review
- **Authorization:** Hub assignment for owner-approved 1.2.5 physical qualification
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** walk1351 on 52a191a9a
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)

## Goal
Measure traversal without colliding with a second representation of the same
walker at the first landing. Diagnose the physical786 traces before changing code.

## Scope
Only Unity and Godot disposable volume probes and focused offline tests.
Keep all received geometry, support queries, routes and movement criteria.

## Likely files
tools/ll125/volumes/probes/VGProbe.cs, glive.gd and ../test_walk.py.

## Acceptance criteria
1. Check owner 305 and the signed native capsule geometry against raw tracks.
2. Only the first stair controller in each direction may ignore its matching
   Walker capsule. Unexpected identities or geometry must never exempt a solid.
3. Keep all eight walks, physical movement, grounding, tick limits, traces and
   destination checks. Record whether the pair was isolated for native retest.

## Tests and checks to run
Run focused CPU regressions including mismatched geometry, independent testing,
review, fragment and diff checks. Hub owns fresh engine runs and joined checks.

## Risks and edge cases
Godot exceptions apply to a whole body. Reject compound candidates. Native
physics must confirm the result before granting traversal credit.

## Documentation to update
changelog.d/1351-walk-controls.md and Hub evidence.

## Outcome
Unity started at X 26.5 after moving from 26. Godot started at Y 1.773346.
The downward stops were .50 and .480108 from the capsule axis. Both match
the .30 + .18 radii with Unity skin .02. Guard the pair by owner and geometry.
Keep the pre-move check and also require post-move horizontal arrival.
Run py -3 -B tools/ll125/volumes/test_walk.py for offline trace and source
checks. The Hub must verify actual pair filtering and all eight walks per engine.
