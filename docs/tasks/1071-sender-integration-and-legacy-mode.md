# 1071: Sender integration and legacy mode

- **Status:** approved for dispatch
- **Authorization:** owner-approved 1.2.5 plan, Hub 1071 on 439a18a3
- **Requirements:** R-05, R-06, R-10, R-11 preserve rendering, exchange, camera and bake messages. Q-03 test mixed peers, Q-04 and Q-06 keep networking asynchronous, Q-05 avoid scene edits.
- **Decisions:** ADR 0055, 0086, proposed 0211 and 0212
- **Implementation:** sender owner
- **PR:** Hub integration

## Goal
Allow mixed Live Link clients to connect and reconnect independently.

## Scope
Environment follow-up on db998174b. Audit all 50 captured connections against native decisions. Require an explicit environment preview capability in addition to lights before sending owner-zero descriptors. Always preserve legacy world traffic. Preserve rejection and application receipts exactly for negotiated attempts, including unsupported data. Verify absence, mismatch, busy, opt-in and reconnect cases, and distinguish a skipped operation from a successful application.

Joined follow-up approved on 48a814e1. Wire production sender modules to negotiated receivers, provide UI status and stable scene context, handle bound application acknowledgements and retain fallback where a receiver lacks support. Keep transient scenes distinct, never use a peer name to grant edits. Coordinate any required network changes with the owning writer.

Negotiate 1063 per connection, delegate extension work through bound sessions and retain legacy delivery. Receiver edits, asset persistence, queue policy and installation belong to their owners.

## Likely files
src/editor/livelink.{cpp,h}, src/editor/ll125/ll125_session.{cpp,h}, tests/ll125/test_1071.cpp

## Acceptance criteria
1. Four different offers produce only targeted announcements, including late hello.
2. Busy, malformed and old peers cannot receive feature traffic. Disconnect, scene switch and reconnect invalidate stale work without resetting unrelated peers.
3. Preserve legacy scene, animation, AC2 and VG1 delivery.
4. Check joined traffic against all four adapters, reject stale ACKs, cancel on session changes and distinguish queued, applied and failed work.
5. Route only validated resources. Verify stable identity on reopening saved scenes and ensure unsaved work stays transient.

## Tests and checks to run
CPU session fixtures then Hub mixed socket and slow reader checks, affected Live Link groups, Windows/Linux editor stress and CI per ADR 0134.

## Risks and edge cases
Connection IDs can be reused on restart. Scene serials alone cannot establish persistent ownership. No grants from negotiation.

## Documentation to update
changelog.d/1071-sender-integration-and-legacy-mode.md

## Outcome
The db998174b driver recorded the same valid gradient on 50 connections. Each received a matching legacy world first. Unity, Godot and Blender rejected the optional preview 40 times in total. Unreal applied 10 approximate previews. The sender now requires both `lights=1` and `environment=1` for owner zero. The payload and receipt stay on the lights channel. Skipping an unnegotiated preview produces no acknowledgement. HDRI-only adapters should keep the legacy world until they support the broader preview contract. Actual rendered appearance and new live receipts require a coordinated rerun.

Joined sender on 48a814e1 consumes 1074 bounded inbound lines, 1073 asset staging, 1076 explicit atlas submission and 1083 saved-scene tokens. Material extensions follow the legacy texture and mesh queue. Direct acknowledgements require matching owner, feature, session and revision. Per-peer transform review starts stopped, uses 1082 validation, and writes local decision records before applying changes. Replay after a process restart is not automatic. The joined Blender CPU parser accepted a material fixture and rejected wrong keys and stale sessions. Actual four-editor traffic and native sender execution remain Hub checks.

### Original isolated candidate
The candidate uses 1063 offers, 1074 queues, 1076 completed bake keys and 1079 lighting descriptors. Review identified stale probe revisions and missing retirement. Probe delivery now requires explicit lifecycle support and sends matching body and envelope revisions. Independent tests include a late hello, paused queue, stale binding, probe movement and removal. The 1127 CPU reader parsed three sample lines under three fragment patterns and rejected truncation. Joined native execution, slow readers, legacy groups, timings and CI remain Hub checks. No application acknowledgement, automatic reverse edits or persistent identity from transient scenes.

## Joined receiver capability check

Have Unity, Godot and Unreal explicitly offer environment previews alongside their light handlers. Require real gallery receipts, inspect unsupported cases separately and keep legacy traffic unchanged. Verify the Unreal handshake and validate all four recorded client offers before counting coverage.
