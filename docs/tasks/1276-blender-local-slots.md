# 1276: Preserve local Blender slots on reopen

- **Status:** in review
- **Authorization:** Hub follow-up to 055 on codex/artist126-blender after Blender 5.2.2 failure in D:/blab/p126/blender-reopen-cc02c90
- **Requirements:** R-04, R-06, R-11, Q-03 through Q-06
- **Decisions:** ADR 0055. Local slot data is not sender authority.
- **PR:** Hub integration pending

## Goal and files
In bridges/blender/blendity_livelink/apply.py distinguish absent sender material keys on re-adoption from an explicit list. Preserve the mesh and locally edited slots on replay. Keep validation of explicit sender slots before deferral. Check related LOD behavior. No wire change.
## Acceptance and tests
Use tests/artist126/blender focused Python tests for a replay with no sender list, a local single material, shared data and two faces with higher material indices. No error, replacement or change to local assignments. A packet with the same indices and an insufficient explicit sender list must still reject before writing or deferring. Keep original undeclared-list initial import working. Test malformed slot values and existing scene and lighting suites. Hub reruns Blender 5.2.2 write/read with the 1116 fixture hunk in requests/blender.md and companion explicit-slot case. No local engine launches.
## Documentation and outcome
Update bridges/blender/README.md if needed and changelog.d/1276-blender-local-slots.md. Record focused checks and independent review before Hub handoff.

## Outcome

Mesh and LOD face slots are checked against the current sender list. A complete object header without
materials clears the previous sender list without rewriting native slots. The existing ownership check
keeps shared mesh data and local material assignments on replay. The current sender supplies at least
one key for meshes with a renderer (`src/editor/livelink.cpp`, `materials_of`).

Blender 5.2 bundled standalone Python passed 28 bridge unit tests with
`-B -m unittest discover -s tests/artist126/blender` and 4 legacy checks with
`-B -m unittest discover -s tools/ll125/tests/1116`. The new tests in `test_scene_rig.py` reproduced
replay, LOD and stale list failures on the prior code, and cover initial import, malformed index values,
and explicitly insufficient lists after the fix. Hub confirmed Blender 5.2.2 write and read on the working candidate. Sparse slots passed at D:/blab/p126/blender-reopen-f5c98bd and all slots, UVs and assignments passed at D:/blab/p126/blender-reopen-907b311. Independent test engineer slots_test confirmed coverage. Final CPU suite passed 28 focused and 46 historical cases plus the 1118 dispatcher.
Independent reviewer slots_review approved. Clarified skipped protected LOD updates in the guide and fragment.
