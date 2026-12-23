# 1035: Generate Volumes From Rooms

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Present an asynchronous checked-row preview for live rooms, baked interiors and mixed selections. Offer purpose, preset and grouping defaults plus locked, failed and stale states.

## Scope

Own Generate Volumes From Rooms within Blockout and baked regions. Start inputs from 1008. Additional acceptance inputs from 1021, 1028, 1029, 1030, 1031, 1034. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- src/editor/vg124/generate.h
- src/editor/vg124/generate.cpp
- tests/vg124/test_1035.cpp
- docs/tasks/1035-generate-volumes-from-rooms.md
- changelog.d/1035-generate-volumes-from-rooms.md

## Acceptance criteria

1. Apply only checked valid regions as distinct sensor owners in one Undo. Show before and after member counts. Keep rooms editable, geometry unchanged and rejected rows intact.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Blockout and baked regions acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Implementation and verification decisions

Use an editor-owned GenerateState and a cancellable worker on captured inputs. Recheck source freshness and locked groups at Apply. Use distinct owner-local analytic members with stable room provenance on existing owners per the Hub contract. Stage model and profile changes together and record a single edit only on success. Provide explicit review rows for unsupported geometry and inference without a reliable seed. Expose per-room and shared grouping, target purpose and profile choice.

Test mixed checked and unchecked rooms including two sharing a baked owner, locked and failed rows, cancellation, stale sources, old empty scenes, repeat generation and member counts. Verify geometry and selection preservation and one-step Undo on the joined editor. Independent test-engineer and code-reviewer follow implementation.

## Implementation handoff

The Generate page uses the 1026 editor adapter, with capture and freshness from `sources.h`, fit from `interior.h`, grouping from `portals.h`, retained recovery from `baked.h`, explicit seeds from `inference.h`, group creation from `commands.h` and stable replacement from `regenerate.h`. A preview token binds every Apply to its source capture. The panel routes successful batches through one editor undo commit. Known deleted live sources can be retired by checking their explicit retirement rows. These rows start unchecked and require a directly selected live owner with a coherent snapshot. Apply verifies that the source is still absent.

Baked suites lack proven openings and remain separate under suite grouping. Retained baked box recovery uses its verified authored boxes. The live fit accounts for obstructions supplied by the live snapshot. Edited bakes without verified recovery require an explicit one-mesh owner-local seed. The independent test engineer added eight cases in tests/vg124/test_1035.cpp, including two seeds on one mesh and real editor clicks through Undo. The independent reviewer approved the revised implementation after checking inferred geometry conflicts, idle preview wakeups and row diagnostics. Joined runtime verification remains with the Hub.

Nonempty conservative live fits are unchecked and show the reason for review. An explicit check permits a conservative fit that preserves existing generated members. A planned retirement from a conservative fit blocks the row. Empty fits are failed. When the live portal planner cannot certify grouping, the preview explains the fallback to individual rooms.

A mesh accepts one inferred region. Repeating a seed with the same box geometry does not duplicate members. A seed that produces different geometry is marked for review and preserves the current inferred region. The editor polls while the preview job runs and displays rejected staging reasons alongside each affected row.
