# 0953: Auto Collider physics bindings

- **Status:** in review
- **Authorization:** Owner approved 0932–0970 through Hub dispatch on 2026-12-21.
- **Requirements:** R-01, R-02, R-03, R-08
- **Decisions:** ADR 0196 and 0932 model extension
- **Implementation:** 0953 worker
- **PR:** Hub integration pending

## Goal
Play against validated compound parts while preserving existing scenes.

## Scope
- Bind current static parts and explicitly enabled convex moving sets to Jolt. Resolve material and filter values before creating bodies.
- Exclude fitting, serialization, UI, bridge work and new fallback solvers.

## Likely files
- src/scene/physics_jolt.cpp, physics.h, ac123/physics.* and tests/ac123/test_physics.cpp

## Acceptance criteria
1. Apply scale once and reject invalid shapes, stale sources and moving sets without opt-in. Preserve explicit Collider and legacy handling.
2. Verify contact response and positive inertia at authored mass. Sensors report overlap without impulse or mass. Both masks must consent. Resolve materials or diagnose unsupported settings.
3. Report limitations of sphere fallback and unsupported moving combinations. Existing physics checks remain green.

## Tests and checks to run
- Hub runs ac123, physics and editor on Windows and Linux with Jolt and fallback, then CI and joined route tests. Worker runs isolated source checks.

## Risks
Jolt compound mass and offset handling, nonuniform transforms, stale components and sensor semantics.

## Documentation to update
changelog.d/0953-physics.md

## Outcome
Implemented the Jolt binding and nine regression cases. Clang 21 syntax checks passed with Jolt headers and without Jolt using a temporary include overlay for 0932 and 0952. The independent tester checked 16,384 mask decisions and identified missing offset inertia and precedence coverage. Both cases were added. Independent review passed after switching to installed_compound and testing duplicate rejection. Changelog and staged whitespace checks passed.

Hub must run ac123_physics, physics and editor on the joined build. Actual Jolt contacts, sensor counts, inertia and fallback warnings remain unverified. Standard Play skips unresolved named materials. A caller with a material registry can pass it through physics_create_with_defaults. The physics reader checks evaluated geometry and live body settings. It does not independently recompute opaque editor fit options or dependency strings.
