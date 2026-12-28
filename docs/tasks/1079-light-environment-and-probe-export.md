# 1079: Light, environment and probe export

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 plan, task 1079
- **Requirements:** R-05, R-11, Q-03 through Q-06. R-06 file formats and R-10 camera filters unchanged.
- **Decisions:** ADRs 0055, 0116, 0183, 0205 and proposed 0214
- **Implementation:** sender worker
- **PR:** hub integration

## Goal
Let receivers follow evaluated lights and sky rotation and distinguish indoor probe settings from reusable samples.

## Scope
- In scope are optional versioned JSON bodies, per-owner evaluation, influence and capture provenance.
- The caller owns negotiated delivery, scene identity, revisions, changed-field tracking and asset transfer. Leave legacy output, native overrides and projects untouched.

## Likely files
- src/editor/ll125/ll125_emitters.{h,cpp}
- tests/ll125/test_1079.cpp

## Acceptance criteria
1. Match renderer array and path poses after movement with stable ordinals, physical assumptions and shadows.
2. Preserve rotated HDRI settings without sending a filesystem path.
3. Distinguish placement from frozen samples. Reject malformed data and discard samples after placement or lighting changes. Allow fresh capture after recovery.

## Tests and checks to run
- Unit group ll125_1079, Editor, Live Link, Windows and Linux, both dependency modes via hub.
- Editor and responsiveness stress, simultaneous receiver run, reload and GPU comparisons via hub.

## Risks and edge cases
Keep read-only evaluation on the scene thread for dirty owners. Bound payloads, allow worker serialization of detached captures. Never mutate Undo. Distinguish unknown source units and missing assets.

## Documentation to update
- changelog.d/1079-light-environment-and-probe-export.md

## Outcome
Implemented optional JSON bodies and detached native captures. The independent test author identified an existing-sky flag missing from the SH payload. The exporter now preserves it and checks the native bake key. The shared spot fixture parses and gives 25 lux at two metres under the stated candela assumption. Native execution, joined delivery, reload and timing remain with the hub.
