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
