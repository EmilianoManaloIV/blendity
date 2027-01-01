# 1475: Update in place

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task L1 for local implementation and hub-approved sender integration with L2, L3 and B2, plus the approved mixed-client and owner-removal regression repair and hub-approved VG1/lightmap late-pair replay repair
- **Requirements:** Q-03
- **Decisions:** ADRs 0178, 0212 and 0221 for existing ownership and revision rules
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Keep a managed mesh address stable across validated geometry updates. Preserve placement and renderer references. Reject malformed geometry before publication.

## Scope
- In scope for L1 is the behavior below. Dependencies include C2, C4.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/scene/link_update.h and .cpp, src/editor/livelink.cpp geometry messages, tests/test_link_update.cpp. Provide a separate wiring patch for shared editor settings and livelink.h. Hub owns registration. A1 to A4 own native commits and persistence.

## Acceptance criteria
1. Replace geometry only after validation. Confirm the destination mesh identity, object references, material slots and UV channels survive.
2. Preserve existing project data and unaffected behavior.
3. Use C2 scoped level keys and C4 journal semantics for committed updates to a managed, decoded static mesh. Refuse stale, misrouted or incomplete input. Preserve omitted UVs only on matching corner layouts.
4. Send the existing ll125 mesh_<owner> asset token as meshSource on mesh, lodmesh and deform only for paired peers offering geometry126=1 and managed127=1 (C6). Keep placement and revision126 fields intact. Group compatible static placements by actual shared mesh reference and choose a deterministic following owner. Never infer sharing from names, content or duplicate metadata. Recompute on removal and rebind. Keep L2 quarantine and ownership proof native.
5. Send L3 mode on managed geometry. Route changes alone force fresh full geometry at every level. Order held placements before source changes and following placements after the source. Gate stale completions and keep legacy frames unchanged.
6. Use B2 export_owner for projected inventory, object and geometry IDs on snapshots and comparisons. Use the active member for geometry and transforms. Include mixed-client, mode-only, rebind and projected identity checks.
7. On first paired replay after a discarded pre-pair snapshot, restate VG1 box groups, lightmap pages, binds and baked geometry only to the newly paired recipient. Preserve collider replay and rising per-client sequence numbers. Keep idle comparisons quiet. Exercise the late-hello ordering deterministically using the Live Link test controls in src/editor/livelink.h and .cpp and tests/test_link_update.cpp.

## Tests and checks to run
Run link_update, livelink and editor in scratch under hub scheduling. Check identity, material slots, UV0/UV1, replay, stale input, ownership scope, invalid slots and malformed geometry. No modeling operator changes.
For the two-level mixed-client fixture, only a base mesh may omit level. Require level 1 explicitly on lodmesh. After removal of the canonical placement, verify both full frames name the surviving borrower as their own source with mode follow. Native resource promotion remains an A1 acceptance check.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1475-l1-update-in-place.md

## Outcome
Local implementation on 5e67f8624. See link_update::upsert, Link::Impl::worker_loop and tests_link_update. Static checks only. Joined build, loopback tests and native adapter verification await hub scheduling. The C++ destination helper requires an exclusively managed static resource. Native adapters own their resource transactions.
The mixed-client test now checks both levels before and after owner removal. See tests/test_link_update.cpp wall_level and tests_link_update. Static inspection of Link::Impl::refresh_instances shows a new owner invalidates the previous geometry and LOD baselines. Unity PromotePlacement still needs native verification with a retired previous owner.

Late pairing repair after L-collider-review.md. Link::Impl::sync invalidates only the introduced recipient’s VG1 memberships and lightmap receipts. The added tests_link_update loopback case checks two recipients, sequence advancement, page, bind and baked mesh replay, collider order and idle suppression. Patch checks only. Execution awaits a hub slot.
