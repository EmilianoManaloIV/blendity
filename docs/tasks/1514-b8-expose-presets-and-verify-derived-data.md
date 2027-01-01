# 1514: Expose presets and verify derived data

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task B8 for local implementation
- **Requirements:** B-01, B-02, B-03, B-05, Q-03
- **Decisions:** ADRs 0129 and 0179. Reuse the sphere shape with editable initial values and existing worker rebuilds.
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Create Domed Ceiling and Observatory as editable spherical rooms. Expose solid and hollow hemispheres and full spheres. Persist height, cut, orientation, open rim and aperture alongside existing room settings.

## Scope
- In scope for B8 is the behavior below. B7 supplies geometry. The joined test uses B4 Compound and B2 conversion with B3 capture. B5 Union already produces a mesh. B6 Smart needs shared walls, which the separate dome and entrance do not have.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/editor/blockout_editor.cpp for menu, creation and outline, src/scene/blockout_object.cpp for BlockoutPiece::reflect only per B7, tests/test_blockout_dome.cpp and the round fragment. Hub owns registration, Learn and legacy rejection test updates. B1 owns snapping.

## Acceptance criteria
1. Edit a dome preset in the menu and Inspector, then combine and convert. Verify UVs, collision, door links, lighting invalidation and one exported shape after reload.
2. Preserve existing project data and unaffected behavior.

## Tests and checks to run
Check menu creation strings, reflected Inspector changes, invalid dimensions, scene round-trip and joined combine/convert with derived data in scratch. Run blockout, editor and blockout stress. The hub schedules native runs.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1514-b8-expose-presets-and-verify-derived-data.md

## Outcome
Implemented in blockout_editor.cpp (parse_piece_words, add_piece, blockout_menu_items and sphere_wire) and blockout_object.cpp (BlockoutPiece::reflect). tests_blockout_dome covers menu clicks, an Inspector toggle, shape edits and refusal, lightmap key invalidation, Compound, conversion, reload, UVs, mesh collision, a linked leaf in the accompanying room and one OBJ shape for the dome via export_owner.

Static checks passed on 5e67f8624 plus local changes. clang++ -fsyntax-only -std=c++17 -D_CRT_SECURE_NO_WARNINGS used a temporary VFS overlay of the B2 blockout_pair.h, B4 blockout_compound.h and B7 blockout_object.h producer headers. git diff --check and py -B tools/dev/changelog.py check passed (471 fragments).

Review repairs 5 and 7 authorized by the hub cover tests/test_blockout.cpp, tests/test_blockout_dome.cpp and src/editor/lessons.cpp. Verify default sphere room creation, negative radius and excess cut refusal, the Rooms observatory exercise and the three placement modes. The Smart Combine preview has its own prerequisite in Rooms so the existing four-command join exercise still ends with a single object.

The joined B2 blockout_pair::convert now copies the explicit collider. The dome tests retain the active collider and reload assertions. Native execution, integrated export and engine delivery remain unverified pending hub coordination.