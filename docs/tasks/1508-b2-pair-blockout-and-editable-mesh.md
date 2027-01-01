# 1508: Pair blockout and editable mesh

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task B2 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Convert the selected Blockout or its piece to a separate editable mesh while retaining the hidden live original. Switch the displayed object or select either for Inspector edits independently. Keep legacy Bake and Unbake available for unpaired objects.

## Scope
- In scope for B2 is the behavior below. Dependencies include C2, C3.
- Exclude publication, deployment and unrelated changes.

## Likely files
| Owner | Paths |
| --- | --- |
| B2 | src/scene/blockout_pair.h and .cpp, src/editor/blockout_conversion.cpp, tests/test_blockout_pair.cpp, this spec and fragment |
| Hub | GameObject peer ID, scene cloning and optional scene object token, editor declarations, Inspector and command dispatch, exporter identity projection, Learn and registration |

Follow the Blockout snapshot contract in ADR 0129 and the existing scene ID references in BlockoutBaked. C2 supplies durable placement identity via the original object. Pair links are scene-local, outside C3 project defaults. B3 owns rebuild reconciliation.

## Acceptance criteria
1. Convert, switch visibility, edit properties, save, reopen and undo. Verify reciprocal links and only one active export identity.
2. Preserve existing project data and unaffected behavior. An unpaired scene writes no new tokens. Ordinary duplication cannot relink the originals.
3. Reject missing, failed or empty results and stale links without mutation. Repeat conversion must leave the edited mesh intact. Use one undo step per conversion or visibility change. Selecting properties alone leaves visibility unchanged.
4. Round-trip source settings, editable geometry, independent renderer settings and reciprocal IDs through the scene writer and reader. Both display choices resolve to the original export owner. Never emit a second identity if both objects are accidentally active.

5. Per the approved B8 repair, preserve an explicit ColliderComponent on the editable partner with independent ownership and settings before and after reload. Keep saved compound data on the original.

6. Approved review repair 1 covers src/editor/editor.cpp in the joined patch. Filter immediate and queued model export items after pending work settles. With both partners active the whole-scene OBJ must contain only the edited geometry.
7. Approved review repair 4 rejects partial or stale builds before conversion. Keep the original active, unpaired and unchanged when a mesh operand disappears. B3 owns the shared conversion and rebuild guard in its joined patch.

## Tests and checks to run
Exercise the acceptance case and a failure path in scratch. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1508-b2-pair-blockout-and-editable-mesh.md

## Outcome
The local candidate on 5e67f8624 includes the shared object links, scene persistence, editor actions and B3 capture. Conversion also copies the explicit collider independently. The B2 review patch targets that joined candidate and keeps all five existing cases.

For findings 1 and 4, Editor::export_objects resolves the visible partner after job completion, including calls from Editor::export_wait_poll. The added test in tests/test_blockout_pair.cpp inspects actual OBJ output for immediate and queued exports. The B3 patch adds blockout_pair::complete_surface and tests a missing operand through conversion and replacement in tests/test_blockout_reapply.cpp.

Static verification covers patch application in scratch and py -B tools/dev/changelog.py check. The six paired cases, dome, reapply, editor, blockout and engine export remain pending the hub's native slot and independent re-review.
