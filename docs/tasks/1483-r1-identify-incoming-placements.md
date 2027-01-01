# 1483: Identify incoming placements

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task R1 for local implementation
- **Requirements:** Q-03 and the 1.2.7 Live Link reference brief
- **Decisions:** ADR 0212 and ADR 0221
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Identify native engine placements before automatic reference extraction using C2 keys. Preserve world matrices including shear from nested transforms.

## Scope
- In scope for R1 is the behavior below. Dependencies include C2.
- Exclude publication, deployment and unrelated changes.

## Likely files
- R1 owns src/scene/reference_identity.h and .cpp, tests/test_reference_identity.cpp, this spec and its fragment. C2 owns link_identity. The Hub owns registration and shared adapter wiring.

## Acceptance criteria
1. Use engine scene and instance identity. Keep distinct transforms for shared geometry. Exclude Blendity-generated objects on intake.
2. A move or mesh replacement keeps its placement key. Separate engines, scenes and components cannot alias. Reject missing identity, foreign scope, unknown origin and malformed world matrices.
3. Preserve existing project data and unaffected behavior. Intake is read-only, with no changes to manual snapshot import or persistence.

## Tests and checks to run
Check the fragment. In Hub slots run tests_reference_identity (filter R1 reference) and editor on Windows and Linux with scratch project and trash. No geometry operations or stress sections.

## Risks and edge cases
The adapter supplies trusted engine, scope and placement provenance. Rejection never proves deletion. R4 handles revision ordering.

## Documentation to update
changelog.d/1483-r1-identify-incoming-placements.md

## Outcome
Implemented reference_identity::identify and three focused cases in tests/test_reference_identity.cpp. Checked against C2 link_identity.h and .cpp in the producer tree. py -3 tools/dev/changelog.py check passed (471 fragments). Hub registration, native provenance wiring and joined Windows and Linux test runs remain pending under the shared resource schedule.
