# 1099: Unreal receiver integration

- **Status:** in review, approved for dispatch by owner under 1.2.5
- **Authorization:** Hub 1099 at 439a18a3
- **Requirements:** R-05, R-10, R-11 preview dispatch, R-06 import compatibility, Q-03 through Q-06 tests, bounded tick and transaction boundaries
- **Decisions:** ADR 0123, 0134, pending 0211 session contract
- **Implementation:** Unreal receiver worker
- **PR:** Hub integration

## Goal
Follow the active editor level safely while preserving authored actors.

## Scope
Own client, protocol, module and applier integration. Asset generation, volume implementation, reverse proposals and rendering belong to 1100–1106.

## Likely files
BlendityLinkApplier, BlendityLinkClient, BlendityLinkProtocol, BlendityLiveLinkModule and tools/ll125/tests/1099.

## Acceptance criteria
1. Retain legacy traffic. Advertise only registered features and reject stale extended traffic.
2. Keep previews transient, never adopt authored actors by tag, and reconnect on world or current level changes.
3. Stop application during Play. Refuse explicit durable actions against dirty or locked destinations. Never bake on receipt.

## Tests and checks to run
CPU protocol fixtures for negotiation, rejection and reconnect. Hub runs Unreal editor level switch, native actor preservation, Play, dirty and locked levels, undo and reopen, joined Live Link suites and responsiveness stress.

## Risks and edge cases
Transient spawn and cleanup must avoid dirtying packages. Late announcements and reconnect during sync must not grant write permission.

## Documentation to update
changelog.d/1099-unreal-receiver-integration.md

## Outcome
Local implementation on 439a18a3. The panel runs explicit registered actions only after a completed sync, with current-level and Play checks. After an invalid or replaced announcement a fresh sync is required. Transient live_ scene identifiers are preview only. A connection remembers up to 1024 session identifiers, then requires reconnect. Chunk transport is not advertised.

Independent testing supplied tools/ll125/tests/1099/receiver.cpp and README.md. Testing and review prompted guards for initial sync, paused sessions, invalid or replayed bindings, orphaned parts and in-flight sync cancellation. Run py tools/ll125/tests/1099/fixtures.py for the input checks. The captured stream has 70 legacy messages without extension keys. The script checks fixture consistency only. py tools/dev/changelog.py check and git diff --check passed.

Hub must join 1101 for material translation, align tests/test_livelink.cpp line 955 with discovery 1.2.5, compile the portable fixture and Unreal plugin, and run the isolated editor procedure and platform suites. Confirm persistent scene identifiers and sender support before claiming durable actions or acknowledged edits against a 1.2.5 sender. Release and CI evidence remain with Hub.

## Joined integration assignment
Hub approved joining 1099–1106 at 48a814e1 on codex/ll125-join1099. Own Unreal bridge and specific tests. Compile with at most four jobs in D:/blab/p125/s1099, run the portable fixture and isolated NullRHI automation, fix build and integration failures, and verify feature, action and preview lifetimes on the joined code. No GPU, publication, installation or owner project access. Record evidence and remaining gates in the joined return.

Hub follow-up scope includes j1071 and j1130 interoperability plus j1131 headless atlas and qualification probes. Verify applied and rejected receipts, duplicate revision, sender aliases, acknowledgement and echo prevention using loopback. Stage an explicit disposable map for the saved asset and run the static and Lumen probe command lists. Hardware path tracing and rendered parity require separate slots.

## Joined bulk transfer follow-up
Hub assignment on e44cbb77. Implement bounded 1074 chunk assembly against sender 1d61cbe49, CRC, binding, key, revision, gap, malformed and cancellation checks. Apply assets only to matching receiver-owned previews and inspect imported RGB pages against verified triangle positions and UV2 without replacing native lighting. Stage atomic changes, reject stale or unsupported input, preserve explicit durable actions and Undo. Verify with portable and isolated Unreal tests before enabling capabilities. No GPU or publication.

### Joined results
Windows Unreal 5.8 Development build succeeded with MaxParallelActions=4. The final isolated NullRHI run returned 0 with ten successful automation entries. LiveSession is conditional and had no external sender. JoinedReceiver ran a loopback peer, map replacement, stale rejection, dirty and locked refusals, application receipts and reverse transform proposal. Bulk ran 25 generated cases with raw and compressed chunks, shared material and texture identity, rejected CRC and UVs, rollback, cancellation, placement-only rebake, local override retention and one-step Undo of a durable copy. The earlier saved Room reopened for three independent command sets. Static CPU eligibility, Lumen refusal, stale and unsupported page refusal and tone-mapped RGB inspection passed. No GPU or completed native bake claim.

The bulk assignment supersedes the original no-transport decision. Offer transport, assets and atlas version 1 with acknowledgements. Require current matched legacy geometry, material slots and placement. Reject unsupported maps, mismatched geometry, missing resources, directional and mask pages. Preserve a separate UV2 description for explicit copies. The receiver trusts the sender's lighting identity within a generation and checks consistency, current actor pose and source triangle corners. It does not recompute the sender's scene lighting hash. Post-assembly mesh and image work is synchronous. Large-world memory and frame budgets, coordinated real-sender transfers, packaged offline launches, rendering and platform CI remain joined gates. See tools/ll125/tests/1099/README.md.

## Offline instance identity follow-up
Retain the positive receiver map ID on each durable Mesh.Copy actor, independent of shared asset identity. Preserve unrelated tags, exclude transient markers and refuse an ambiguous duplicate durable owner before asset creation. Verify distinct owners sharing one saved mesh through disconnect, level save and reload in a disposable editor map. Keep environment registration unchanged. Run CPU checks now and defer native automation, cook and floor-hit qualification to Hub slots.
