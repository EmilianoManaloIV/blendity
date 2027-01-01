# 1463: Prepare the shared test room

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task C5 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Prepare the shared test room as part of the approved 1.2.7 artist workflow.

## Scope
- Generate a disposable Blendity scene and an engine-only nested prefab. Reuse tools/artist126/room/a126_room_fixture.py for scene records and geometry. No task dependencies.
- Exclude publication, deployment and unrelated changes.

## Likely files
| Owner | Source | Tests | Documentation |
| --- | --- | --- | --- |
| C5 | tools/verification/room127.py and room127/ | tools/verification/room127_test.py | this spec and round fragment |

No overlap with other plan.json prefixes. No shared registration.

## Acceptance criteria
1. Include six instances of a wall, a mirrored ceiling, alpha textures, HDR lighting, a doorway, stairs and a nested engine prefab. Record counts and bindings.
2. Preserve existing project data and unaffected behavior.

## Tests and checks to run
Run py -B tools/verification/room127_test.py. Parse scene records independently, compare mesh and material bindings, transforms and counts, inspect PNG alpha and RGBE highlights, and check the nested prefab. Verify deterministic output and refusal of existing destinations, changed records and missing assets. Native import and Unity instantiation require a Hub slot. No editor or geometry algorithm changes.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1463-c5-prepare-the-shared-test-room.md

## Outcome
On base 5e67f8624, run `py -B tools/verification/room127.py prepare NEW_DIRECTORY` and
`py -B tools/verification/room127.py verify DIRECTORY` before edits. Use the generated directory
as the scratch project. The verifier compares baseline files and ignores extra files.
`room.json` indexes the meshes and materials used in `room.scene`. Wall IDs 10 through 15
share mesh 0 and material 0. All six start linked to the same geometry. Use IDs 14 and 15
for the freeze and unlink trials. Ceiling 20 has negative X scale and shares slab 1 with floor 21.
Doorway 22 has a 1.5 by 2.25 metre opening. Stairs 23 have three rises.
See `room127.py` functions `geometry`, `placements` and `fixture` and the readers in
`src/scene/scene_io.cpp` (transform), `src/scene/scene.cpp` (EnvironmentSettings::reflect)
and `src/scene/material.cpp` (Surface Type).

Keep Entry/Bell engine-only. Open the generated engine/project.godot to use Entry.tscn,
or copy engine/Room127Prefab.cs into a disposable Unity project's Assets/Editor and invoke
`Room127Prefab.Create()` once in the receiving scene. Save that scene in the receiving harness.
The builder refuses an existing Assets/Room127 folder.

Five tests passed with `py -B tools/verification/room127_test.py -v` on Windows.
Native load, prefab persistence and connected Live Link behavior await hub verification.
