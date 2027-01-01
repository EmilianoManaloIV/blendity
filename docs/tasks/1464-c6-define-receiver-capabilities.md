# 1464: Define receiver capabilities

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task C6 for local implementation
- **Requirements:** Q-03
- **Decisions:** ADR 0211 (existing feature negotiation)
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Define receiver capabilities as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for C6 is the behavior below. Use the session gate from ADR 0211. No prerequisite rounds.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/core/link_capabilities.h and tests/test_link_capabilities.cpp, with shared registration coordinated by the hub.

## Acceptance criteria
1. Report supported geometry, image, lighting and import features separately. A 1.2.6 peer declines unsupported data without losing its last good result.
2. Preserve existing project data and unaffected behavior. Gate the entire staged commit before mutation. Use explicit feature versions, never the app or release string. Shared sender and bridge wiring belongs to the hub.

## Tests and checks to run
Use parsed 1.2.6 and extended offers with live binding checks. Verify separate groups, PNG-only constraints, mixed requests, reconnect, wrong versions, unknown keys and repeated declines against a staged result. Hub runs link_capabilities and editor on Windows and Linux. No geometry operation or stress change.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1464-c6-define-receiver-capabilities.md

## Outcome
Implemented link127::report, supports and apply_if_supported. The four run_link_capabilities_tests cases use ll125::parse_offer, matches and check. Static audit verified 18 distinct version-one keys across four groups, registered 126 names and seven bounded JSON fixtures. py -B tools/dev/changelog.py check passed for 471 fragments. Hub registration, sender wiring, Windows and Linux tests and independent review remain pending. No native result claimed.
