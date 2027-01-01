# 1505: Qualify Godot

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task A7 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Qualify Godot as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for A7 is the behavior below. Dependencies include A3, L2, L3, L6, L7, R5, R7, I8.
- Exclude publication, deployment and unrelated changes.

## Likely files
- Under bridges/godot own qualify_godot.py, qualification_test.gd, test_qualify_godot.py and addon native_references.gd, project_catalog.gd, project_display.gd and plugin.gd (display status and saved-reference signal). A3 owns managed geometry, link_client, link_applier and project_sync. Hub owns transport and shared wiring.

## Acceptance criteria
1. Run the suite including scene save, reimport and restart. Check that preview-only lighting is reported honestly.
2. Preserve existing project data and unaffected behavior.
3. Extract native static mesh placements using stable saved IDs, ancestor transforms and filter metadata. Skip generated or unsupported nodes. A partial inventory cannot delete.
4. Honor resolved PNG dimensions and managed texture import policy, preserve manual replacements by default, refuse invalid inputs. Keep native lighting separate.
5. Read only verified scoped mesh recovery bytes for an active paired owner. Reject stale bindings and altered files. Reuse the revision126 final path for replay. Hub owns L6 blocking before dispatch and L7 coordination.

6. Hub follow-up authorizes paired referencePoll127 handling per R4-protocol.md, an A3 link_client.gd wiring patch and regression cases in qualification_test.gd. Only saved active matching scenes may respond. Send partial UTF-8 inventories in immutable grants with no implied deletion. Preserve the paired hello budget and legacy behavior.

## Tests and checks to run
Exercise the acceptance case and a failure path in scratch. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1505-a7-qualify-godot.md

## Outcome
Local base 5e67f8624. Six offline cases passed with `py -B bridges/godot/test_qualify_godot.py -v`. These cover scratch isolation, import freshness, log validation, dependency paths and the existing preview-only atlas contract in link_client.gd poll and bulk_atlas.gd prepare. Godot 4.7.2 headless passed all 15 phases with `py -B bridges/godot/qualify_godot.py <Godot-console-exe>` against joined A3 and A7. D:/blab/p127/GodotProof/godot-qualification-93z06l3u contains save.log (19), replace.log (11), restart.log (11) and nine suite reports. The runner verified distinct imported artifacts and matching source hashes. lighting126.log includes the expected corrupt PNG diagnostics and a skipped symbolic link case. Live sender and editor UI remain unverified. No native lighting bake claimed.

The adapter uses [Godot 4.7 SceneState::get_bundled_scene](https://github.com/godotengine/godot/blob/4.7/scene/resources/packed_scene.cpp#L1776) node_ids and src/scene/godot_scene.cpp godot_transform X reflection. Missing saved IDs or unsupported geometry produce partial results only. The Hub must connect plugin.gd native_references_ready to scoped R1-R7 intake, send resolved PNG metadata to project_display.gd _texture, gate dispatch using L6 and orchestrate fresh revision replay using project_catalog.gd verified_mesh and L7. No new transport or native importer capability advertised.

Joined qualification on Godot 4.7.2 passed all 17 headless phases, including managed preview and terminal replay. The isolated run used bridges/godot/qualify_godot.py, with individual logs under GodotFinal-9a62a21b/godot-qualification-29885r55. Paired editor acceptance is tracked separately in Q4.
