# 1485: Filter automatic imports

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task R3 for local implementation
- **Requirements:** Q-03
- **Decisions:** ADR 0223 (existing project settings)
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Filter automatic imports as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for R3 is the behavior below. Dependencies include R1, C3.
- Exclude publication, deployment and unrelated changes.

## Likely files
| Owner | Files | Responsibility |
| --- | --- | --- |
| R3 | src/scene/reference_filters.h and .cpp, tests/test_reference_filters.cpp, this spec and matching fragment | Construct options, edit C3 choices and evaluate R1 placements. |
| Hub | Shared registration, editor, bridge and inventory wiring | Supply capabilities and metadata, persist edits and hide filtered placements. |

R1 and C3 own separate identity and settings files.

## Acceptance criteria
1. Exercise layers, collections, prefab and visibility filters. Show only options the destination supports and preserve filter choices after reopen.
2. Preserve unrelated settings and inactive choices. Reject unsupported edits. Clearing a field restores its default.
3. Require all active choices. Match exact layer or collection membership and exact prefab. Missing active metadata cannot match. Distinguish unknown visibility from hidden.
4. Keep filtered identities available for reconciliation. Invalid identities are skipped. Neither result means deletion.

## Tests and checks to run
Use tests_reference_filters with R1 native placement and C3 scratch project reopen, capability changes, rejected edits, missing metadata and repeated evaluation. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1485-r3-filter-automatic-imports.md

## Review repair
Finding 6 authorizes the Live Link window, Link and reference session wiring, reference_apply visibility checkpoint and tests/test_reference_apply_session.cpp. Exercise visible fields and recovery days, concurrent saves, disconnect and stale inventory replay after reopen. Preserve the independent tests/test_reference_filters.cpp coverage.

## Outcome
Implemented reference_filters::Filters::options, edit and Filters::evaluate. Tests in tests/test_reference_filters.cpp cover all 16 capability combinations, membership, missing visibility, identity retention, scratch reopen and stale writer rejection.
Static check against C3 project_settings.cpp fields, R1 reference_identity.h and R6-api.md. py tools/dev/changelog.py check passed for 471 fragments. Builds and execution await hub registration and resource assignment under C:/blab/p127/HUB.md. Editor controls, adapter metadata and inventory reconciliation remain shared wiring.
