# 1073: Asset reuse and instancing

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 plan, Hub 1073 on 439a18a3
- **Requirements:** R-05, R-06, R-11, Q-03 through Q-06. R-10 camera filters unchanged.
- **Decisions:** ADR 0055, 0178, 0183 and 1064 identity contract
- **Implementation:** sender CPU module
- **PR:** Hub integration

## Goal
Send a static asset once per connected peer while retaining each prop's transform, material assignments and triggers.

## Scope
- In scope are immutable exact-byte resources, ordered bindings, per-peer revision checks and generated cache lifetimes.
- Extraction, capability negotiation, native overrides, persistent files, wire framing and legacy dispatch stay with their respective owners.

## Likely files
- src/editor/ll125/ll125_assets.h and .cpp
- tests/ll125/test_1073.cpp

## Acceptance criteria
1. A thousand racks share one mesh. One edit splits only that instance. Texture, page and material reuse respect type and exact bytes.
2. Stale, foreign or cancelled updates leave the prior state usable. Reconnect resends resources.
3. Final release retires generated session handles only. No native asset writes or deletes.

## Tests and checks to run
CPU fixtures for sharing, isolation, cancellation, replacement, release and replay. Hub runs joined native group, editor stress, mixed peers and Freight scene.

## Risks and edge cases
Include interpretation and dependencies in canonical payloads. Keep matching off the frame path and undo in the source editor. Separate sessions even for peers with identical names.

## Documentation to update
changelog.d/1073-asset-reuse-and-instancing.md

## Outcome
Added PeerAssets with staged cancellation, a unique payload byte limit and a placement-only path.
Independent CPU fixtures target ll125_1073. An exhaustive Python reference-count model checked
64,000 combinations of prior, replacement and unrelated slots (length 0–3 over three handles).
The changelog fragment check passed. Native execution, joined sender integration and live checks
require the Hub slot with 1064, 1067 and 1123. Review and candidate evidence go to the Hub return.

## Joined integration on 48a814e1
Approved by Hub for j1073. Add src/editor/ll125/ll125_asset_adapter.h and .cpp.
Use the negotiated peer session to stage static instance resources with 1072 field deltas,
1080 material extraction and 1081 scope scheduling. Preserve legacy traffic and native overrides.
Only commit an extension after matching application receipt. Cover shared geometry, changed
placement, rejected delivery, unsupported peers and removal. Hub owns builds and live checks.
