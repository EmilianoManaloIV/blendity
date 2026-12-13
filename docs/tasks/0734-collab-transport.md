# 0734: Approved peer transport

- **Status:** in review
- **Authorization:** Owner-approved shared-project plan, Hub assignment 0734 on PR #535 at 8202e426. The owner removed the earlier 50% cap.
- **Requirements:** Shared project transport, C-02, C-04
- **Decisions:** ADR 0167 (Hub), ADR 0001
- **Implementation:** Task 0734 worker
- **PR:** Hub integrates

## Goal
Exchange ordered, reliable binary messages with an explicitly approved peer over LAN or internet.

## Scope
The transport owns one peer connection per instance, candidate gathering, authenticated invite exchange, optional signaling, discovery and relay policy. Hub owns registration and integration. Editor UI and project serialization belong to other tasks.

## Likely files
- src/core/collab_transport.h and .cpp
- tests/test_collab_transport.cpp, build and packaging scripts, signaling guide

## Acceptance criteria
1. Reject an unapproved or changed invite before applying its session description.
2. Transfer binary messages in order with per-message and queue limits, including after rejecting an oversized send.
3. Direct host candidates and configurable TURN relay support the same reliable channel. Discovery never approves a peer.
4. Builds without the optional dependency report transport unavailable.

## Tests and checks to run
Exercise two actual peers, both directions, tampering, limits and dependency-free builds. Hub runs joined Windows/Linux editor and transport groups. No geometry stress applies.

## Risks and edge cases
Exchange invite digests independently through an authenticated channel. Bound descriptions, queues and server lists. Test shutdown and incomplete negotiation. Relay verification needs a reachable TURN service.

## Documentation to update
Task fragment and operator guide. Root owns the architecture decision.

## Outcome
Focused group `run_collab_transport_tests()` passed on Windows x64 MSVC 19.51 with upstream v0.25.0 and WSL Ubuntu GCC 15.2 with libdatachannel source commit af4d275e6a61ba3da7ed83dec8d2edb63f51a2bc. Two actual peers transferred 65,536 bytes from host to guest and a five-byte reply, rejected mismatched approvals and failed on a 257th unread message. The WSL dependency-free branch passed. The relay-only run used coturn 4.6.1 on loopback, emitted only relay candidates and recorded successful TURN allocations. No external NAT or macOS hardware was exercised. Windows build.bat resolved the RTC define, import library, DLL and notices for its incremental package. Upstream archive verification and package staging passed with packaging/fetch_collab_sdk.py. Hub owns joined editor builds and CI.

Scratch evidence: Windows `%TEMP%/blendity-0734-sdk/hub_build.log` and `plan/{resolved.json,deploy.txt}`. Linux `/var/tmp/blendity-0734-sdk/{rtc-test,turn.log,build.log}`. Operator instructions and source links are in `docs/guides/collaboration-transport.md`.
