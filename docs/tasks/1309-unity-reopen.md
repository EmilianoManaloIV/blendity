# 1309: Reopen the Unity room offline

- **Status:** in review
- **Authorization:** Hub wiring.json persistunity under approved 1.2.6 task 097
- **Requirements:** 097 destination persistence after recovery and deletion
- **Decisions:** none needed
- **Implementation:** persistunity integration worker
- **PR:** Pending Hub integration

## Goal
Prove that the actual Unity destination keeps the restored room when reopened without Blendity.

## Scope
- In scope is an optional extension to the isolated Unity trial.
- Receiver changes, builds, editor runs and publication are outside this assignment.

## Likely files
- tools/artist126/hub/room/RoomProbe.cs, smoke.py, evidence.py, test_smoke.py, test_lifecycle.py and README.md
- changelog.d/1309-unity-reopen.md

## Acceptance criteria
1. Existing calls and live gates remain intact. Require a fresh disposable project and retain the live receipt and captures on offline failure.
2. With --persist, save the post-delete active scene with Unity's normal asset and scene hooks. Wait for both senders and the first Unity process to exit. Launch a separate held Unity process on that project with isolated discovery and explicitly open the saved scene.
3. Bind evidence to trial, processes and saved file. Reject lost or changed link ownership, mesh positions, UVs, triangles, material slots, recovered ceiling or wall pixels and returned stairs or helpers. Ignore process-local instance renumbering.
4. Document isolated Hub commands and provide offline positive and negative controls. Keep native acceptance pending until witnessed.

## Tests and checks to run
Run py -B -m unittest discover -s tools/artist126/hub/room -v, changelog check and git diff --check. No native stress sections apply to evidence tooling.

## Risks and edge cases
Unity instance IDs change across launches. Keep baked stairs, distinguish transient objects from project assets and reject stale reports. Preserve failure evidence even if live material names fail.

## Documentation to update
Update the local room README and round fragment.

## Outcome
18 Unity offline controls passed, including changed mesh data, stale proof, instance renumbering and offline failure. Shared runner controls passed for Blender (15), Godot (10) and Unreal (15). Independent testing prompted additional local transform and material reference checks. Native compilation, real save/reopen and publication remain with Hub.
