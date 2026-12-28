# 1298: Preserve native room material names

- **Status:** in review
- **Authorization:** Hub assigned the 1157 fixture repair for the approved 1.2.6 overhaul.
- **Requirements:** R-01, R-06, Q-03
- **Decisions:** ADR 0123 for the fragment. No new decision.
- **Implementation:** project implementer, then independent testing and review
- **PR:** Hub integration pending

## Goal
The native material reader and preloader use the file stem after reading Name
(src/scene/scene_io.cpp lines 1885 and 1918 on this base). The generated example
must retain its authored names when assets are resolved in each receiver probe.

## Scope
Repair the synthetic 1157 example and generator only. Leave project loaders,
probe expectations, geometry, indices, images and artist data unchanged.

## Likely files
tools/artist126/room/a126_room_fixture.py, examples/artist126/room,
tests/artist126/room, changelog.d/1298-room-material-names.md.

## Acceptance criteria
1. Use the exact names Floor, Room Walls, Office Ceiling, Room Exterior,
   Stair Finish, Ramp Finish and Room Walls Copy as the seven .mat stems.
2. All quoted material paths in the scene, Blockout overrides and manifest
   resolve with exact case. No stale aliases or case-insensitive collisions.
3. Public fixture matches fresh generation, including on paths with spaces.
   Preserve every existing check and leave the loader untouched.

## Tests and checks to run
Run Windows Python unittest discovery under tests/artist126/room, fixture verify,
case-sensitive path inventory, Clang C++17 syntax check and changelog check.
Hub owns joined native and receiver checks. No geometry or stress code changes.

## Risks and edge cases
Git must track Floor.mat even on a case-insensitive checkout. Preserve name
spacing and distinct wall materials despite shared maps.

## Documentation to update
Record the correction in the 1298 changelog fragment.

## Outcome
The generator derives each asset filename from its authored material name. A
case-sensitive inventory test checks the material files, scene material table,
Blockout overrides and manifest. The public fixture matches a fresh copy byte
for byte, including when generated under a path with spaces. Windows Python
discovery passed all eight tests, and fixture verification passed for the
checked-in example. The native and receiver runtime checks are delegated to
the joined candidate.
