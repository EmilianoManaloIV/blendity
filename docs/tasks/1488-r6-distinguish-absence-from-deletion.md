# 1488: Distinguish absence from deletion

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task R6 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Distinguish absence from deletion as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for R6 is the behavior below. Dependencies include R3, R4.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/scene/reference_inventory.h, src/scene/reference_inventory.cpp and tests/test_reference_inventory.cpp, with shared registration coordinated by the hub.

## Acceptance criteria
1. Disconnect, unload a scene and hide a layer. None triggers permanent removal. Require confirmed deletion or a complete matching inventory.
2. Preserve existing project data and unaffected behavior.

## Tests and checks to run
Exercise disconnected and unloaded sources, partial omissions, filtered and restored placements, explicit deletion and complete absence. Check mismatched engine, project, branch, scene and session, stale evidence, invalid rows, duplicates and truncated batches. Use R1 placement identity, R3 filter decisions and the existing placement revision watermark. Only return evidence to R7, never remove data here. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1488-r6-distinguish-absence-from-deletion.md

## Producer repair after independent review
Finding 5 extends the scope to the four paired producers and their qualification tests. Require direct evidence for each native placement. Keep partial coverage even on successful capture. On disconnect or a different scene, discard prior evidence. Exercise removal versus temporary exclusion and retain receiver regressions.

## Outcome
Implemented reference_inventory::Inventory in src/scene/reference_inventory.cpp. Ingest every declared row before evaluating against a trusted, connected and loaded Source and the R4 checkpoint. Only Deleted can enter R7. The hub owns adapter intake, visibility, cached targets and recovery wiring.

Six tests in tests/test_reference_inventory.cpp cover temporary absence, filter changes, explicit and inferred deletion, R4 replay, mismatched scope and malformed inventories. Static fixture and source hygiene checks passed. py tools/dev/changelog.py check found 471 applicable fragments. Compilation and test execution await the hub build slot and joined C2, C3, C4, R1 through R4 sources. No geometry operator changes.

R6 repair uses Unity ObjectChangeEvents hierarchy destruction, Unreal editor Delete plus level actor destruction, Blender invalidated Object datablocks checked against file-wide identity and Godot detached nodes checked against the saved scene UID and complete node IDs. All four producers send scoped deleted rows alongside partial geometry. See NativeReferences.cs, BlendityReferenceInventory.cpp, sync126.py and native_references.gd. Offline tests/test_blender_references.py passed six dispatcher tests. Native qualification remains pending.
