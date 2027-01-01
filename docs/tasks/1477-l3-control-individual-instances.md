# 1477: Control individual instances

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task L3 for local implementation
- **Requirements:** Q-03
- **Decisions:** ADR 0221 (placement scope) and ADR 0223 (object settings)
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Follow by default. Freeze detaches the current mesh, Resume reattaches the latest active mesh and Unlink keeps a private mesh permanently. Change only the mesh binding.

## Scope
- In scope for L3 is the behavior below. Dependencies include C2.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/scene/link_instances.h and .cpp, instance controls in src/editor/livelink_window.cpp, tests/test_link_instances.cpp and matching fragment. Hub owns registration, shared settings schema with C3, provider access and sender wiring. Engine adapters own native persistence and native edits.

## Acceptance criteria
1. Follow by default. Freeze a copy, resume it, then unlink another. Verify placement and engine components survive each change.
2. Preserve existing project data and unaffected behavior.

## Tests and checks to run
Use six shared placements. Check component identity and local transforms after freeze, replay, source edits, resume and unlink. Check scope mismatch, missing mesh, alias, terminal unlink and settings reload. Run link_instances, a126_settings and editor under Hub coordination. No geometry operator changes. Native shared-wall tests belong to L8 and A6 through A8.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1477-l3-control-individual-instances.md

## Outcome
Local candidate on 5e67f8624. See link_instances::apply and requested, Editor::draw_livelink_workspace and tests_link_instances. py -B tools/dev/changelog.py check passed for 471 fragments. git diff --check passed. No build or native run authorized in the L3 slot. Joined verification requires C2 keys, L1 source, C3 legacy_payload, the Hub settings field and Link::instance_scope, sender integration and bridge handling. See C:/blab/p127/returns/L3-api.md. Transform and component preservation in engines remains unverified.