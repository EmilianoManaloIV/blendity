# 1519: Compare objects and components

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task G5 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Compare objects and components as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for G5 is the behavior below. Dependencies include C2, C5.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/scene/scene_git_diff.h, src/scene/scene_git_diff.cpp and tests/test_scene_git_diff.cpp. Hub owns registration.

## Acceptance criteria
1. Distinguish saved scene, staged scene and last commit. Test stable IDs, shared meshes, renames, deletes and ambiguous data.
2. Preserve existing project data and unaffected behavior. Compare immutable scene bytes from one path in adjacent pairs (HEAD to index and index to disk), separate object properties, transforms and component types, and track shared resource users independently of file-local numbering. Reject ambiguous identities and unsupported input without partial output. No Git writes.

## Tests and checks to run
Exercise the acceptance case and a failure path in scratch. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1519-g5-compare-objects-and-components.md

## Joined review repairs
- Findings 6 and 7 extend the scope to src/editor/git_change_panel.h/.cpp, src/editor/version_control.cpp and tests/test_git_change_panel.cpp. Show staged component rows as read-only for mixed and staged-only modified scenes. Only saved rows may enter dependency review.
- Accept optional reciprocal blockout_peer IDs from scene_io.cpp save_scene_text. Refuse malformed or changed saved pairings before partial staging.

## Outcome
Implemented in scene_git_diff::compare on base 5e67f8624. The reader uses load_scene_text, scene_binary_spans and component reflection. It matches file-local resource references through persistent object ID, component type, field and slot. C2 routes require engine scope and asset IDs that ordinary scenes do not carry. Use this API for three snapshots of one known file only. Compressed files, missing inputs and ambiguous component types need whole-file review. Serialized field formatting differences can appear as changes.

py -B tools/dev/changelog.py check passed (471 fragments). A Python in-memory check of C5 tools/verification/room127.py fixture() found distinct object IDs and six Mesh 0 references. Six native tests in tests/test_scene_git_diff.cpp cover adjacent comparisons, identity, shared geometry, material edits, malformed snapshots and non-mutation. Registration, compilation, native runs and independent review remain with the Hub under C:/blab/p127/HUB.md. No geometry operation or stress change.

The panel regression in run_git_change_panel_tests exercises both status combinations with a staged collider and optional saved light. The linked blockout regression in tests_scene_git_diff covers inactive and quoted names, invalid peers, pairing changes and a separate collider. Both await coordinated native verification.
