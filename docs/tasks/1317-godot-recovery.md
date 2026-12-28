# 1317: Godot paired asset recovery

- **Status:** in review
- **Authorization:** Owner-approved 1.2.6 plan 033–040, Hub wiring 1317
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** ADR 0055, ADR 0212, ADR 0230, existing recovery126 and 1315 catalog126
- **Implementation:** cataloggodot with independent testing and review
- **PR:** Hub integration pending

## Goal
Recover generated Godot assets across reconnect and let an artist request separately confirmed source removal.

## Scope
Paired Godot only. Manage receiver-private files for accepted finals. Never migrate existing or externally addressable project resources, edited data or shared dependencies. Leave unpaired sync unchanged.

## Likely files
- bridges/godot/addons/blendity_livelink/{link_client,project_sync,plugin,project_catalog}.gd
- bridges/godot/project_catalog_test.gd and bridge documentation

## Acceptance criteria
1. Bind native inventory and stable typed IDs to the local project, pair and validated owner. Send ready only for complete current catalog126 inventory.
2. Apply explicit root barriers on replay, keep absent and partial data intact and restore on newer Undo.
3. Preserve Restore, Unlink and opted-in automatic restore. Send reverse only on explicit local action and separate confirmation for the current two-way event. Never infer a request from disappearance.
4. Move only known unused private generated files to Recovery on a matching complete inventory after explicit retirement. Require fresh local permission, current revision, proof of bytes and scope before expiry. Use project days, default seven.
5. Exercise interruption, reopen, duplicate, stale and shared or edited data. Keep file work off idle frames.

## Tests and checks to run
Isolated synthetic fixtures, static checks and fragment validation. Hub runs Godot fixtures, existing project_sync_test and joined sender checks. No engine, build or live projects in this assignment.

## Risks and edge cases
Dropped replies, offline changes, copied scenes, path collisions, interrupted file operations and stale retention settings. Preserve uncertain data.

## Documentation to update
changelog.d/1317-godot-recovery.md and bridge README.

## Outcome
Independent test-engineer added project_catalog_test.gd with native save/reopen,
interruption, separate confirmation, copied-scene isolation, early arrival,
520 successive replacements and enabling archive after 512 active files.
Independent code-reviewer approved tree 39a6f38f948b8ea73b2a3f129372d3cfe1dcee42
after fixes for scene authority, JSON IDs, early finals and full-cache recovery.
Only this outcome changed afterward. Static checks covered five scripts and
three outbound dictionaries against 1315. The changelog check passed 332
fragments and the existing Godot geometry verifier passed two offline tests.

Hub must run the new fixture, project_sync_test and joined sender with
disposable user data. No Godot run or responsiveness measurement here.
Private GLB and PNG copies are separate from the embedded scene resources.
Local permissions gate Recovery and expiry. Full hierarchy and physics
retirement, migration and shared-resource management remain outside this
candidate. Scene saves persist catalog metadata. Interrupted operations
can leave unmanaged copies. See bridges/godot/README.md for limits.
