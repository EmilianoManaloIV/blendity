# 1308: Retain Unity material names across surface updates

- **Status:** in review
- **Authorization:** Owner-approved 1.2.6 room integration, Hub wiring 1308, fixunitynames.
- **Requirements:** Preserve authored Unity material identity during Live Link updates.
- **Decisions:** none needed
- **Implementation:** fixunitynames implementer
- **PR:** Pending Hub integration

## Goal
Floor, Room Exterior and Stair Finish should keep their names. Unity trial D stages 0 through 2 show generated surface labels for keys 1, 4 and 5.

## Scope
Resolve names for explicit Unity material messages before profile selection and retain them for replay. Leave the sender, verifier, wire format, bulk importer and unrelated wiring unchanged.

## Likely files
Unity package Editor/SurfaceProfiles.cs and Tests/Editor/ReplayTests.cs.

## Acceptance criteria
1. Use a nonblank top-level name first, otherwise the current glTF name, preserving full spelling and spaces. A changed glTF name supersedes a cached name.
2. Repeated updates with neither name retain the last authored name for that key. A genuinely unnamed material retains the generated fallback.
3. Preserve current surface parameters and maps, rejection of malformed updates and protection of local material or shader changes.

## Tests and checks to run
Extend existing Unity replay coverage within the 48-case gate. Run focused CPU checks and diff checks. Hub runs Built-in and URP and repeats the real room with the unchanged verifier. No geometry stress applies.

## Risks and edge cases
The sender writes gltf.name through src/editor/livelink.cpp and src/scene/export.cpp (gltf_material_json). Replacing the cached frame with an unnamed update loses the fallback for the next update. Avoid modifying received frames or shared Unity materials.

## Documentation to update
Round 1308 changelog fragment.

## Outcome
Offline comparison using MiniJson and the extracted name-selection code from 08b3bcdf6 reproduced an empty name on the second glTF-only update after a named frame. The revised code kept Room Exterior through three updates. Nine CPU checks passed, including Unicode, whitespace, key isolation and unchanged nested data. The offline Unity gate passed 7 tests and the room suite passed 14. The replay inventory remains 48 cases. The runtime, editor and test assemblies compiled offline using Unity 2022.3.22f1 references. Hub still needs to run the Unity tests and repeat the live room.
