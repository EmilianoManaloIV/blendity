# 1105: Unreal return edits

- **Status:** approved for dispatch
- **Authorization:** Hub 1.2.5 approved 1063–1142
- **Requirements:** R-05/10/11 material, camera and light values only, R-06 snapshot compatibility, Q-03 through Q-06 tests, bounded work and host Undo.
- **Decisions:** ADR 0055, 0086 legacy path retained. Negotiated proposals follow 1069.
- **Implementation:** 1105 Unreal adapter
- **PR:** Hub

## Goal
Propose a generated actor change once with the original field revision for Blendity review.

## Scope
Capture opt-in actor transforms, parenting, camera, light and supported material edits. Exclude topology writes, level operations, transport (1099) and application/Undo (1082).

## Likely files
BlendityLinkSnapshot.h and .cpp, tools/ll125/tests/1105.

## Acceptance criteria
1. A move yields a local metre transform with stable identity and decimal base. Matching acknowledgement suppresses repeat proposals.
2. Reject stale geometry, editor-only or foreign actors, unsupported operations and invalid values without changing the level.
3. Rejection and reconnect preserve local edits. Legacy snapshot export remains separate.

## Tests and checks to run
Run portable proposal tests including duplicate, conflict and recovery plus fragment checks. Hub runs joined Unreal sandbox, second-peer conflict, Undo, reconnect and frame timing.

## Risks and edge cases
Flattened receiver hierarchy, invalid parent references, replaced meshes, imported updates and stale receipts.

## Documentation to update
changelog.d/1105-unreal-return-edits.md

## Outcome
Implemented on 439a18a3 against 1099 receiver hooks. Python passed 1,000 axis cases and guard inventory. Independent testing checked 10,000 additional conversions and legacy export. Independent review approved by inspection after replay, stale component and sequence fixes. Awaiting joined native and editor checks. Host receive routing, persistent authority and non-transform commit adapters remain external dependencies.
## Receiver contract and joined checks

ADR 0217 governs the edits=1 session. The host sends edit_source after applying an authorized actor, parents first. Include version 1, feature edits, peer, scene, session, project, positive numeric actor id (at most 2^53−1), stable target, decimal topology, decimal next sequence and a bases object with positive decimal field revisions. The panel action compares one selected transient generated actor against that snapshot. Send edit_ack with the same envelope and 1069 receipt. Refresh after each terminal receipt with a strictly higher sequence, including conflict. Host validation must compare topology and current authority before approval. Session reset clears all weak bindings. Recovery requires host receipt reconciliation and fresh sources.

The transform is local xyz metres, quaternion xyzw and scale xyz. Hierarchy uses the parent key or root. Light uses legacy intensity, RGB, metre range and full outer and inner angles. Camera uses orthographic flag, vertical degrees and half height in metres at 16:9. Material supports slot zero and dynamic Color RGBA. Numeric values use compact array strings. Only advertise bases with a compatible host validator. No durable actor updates, external assets or automatic background sends.

Run py -3 tools/ll125/tests/1105/check.py. For a Hub CPU slot compile tools/ll125/tests/1105/return.cpp with the module Private/BlendityLinkProtocol.cpp, Private and Public include directories, C++17 or newer and assertions enabled. Run in scratch. In Unreal move A and B, replay both sources, submit A then refresh A and B. Only B should remain sendable. Replace a mesh, replay its old source twice and verify no send. Test conflict then a delayed duplicate receipt, undo, lost acknowledgement, reconnect, editor-only actors and level switches.
