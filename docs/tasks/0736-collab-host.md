# 0736: Host and join shared projects

- **Status:** in review
- **Authorization:** owner instructed implementation of the approved hosting, permissions, succession and Scrum plan after confirming join and access preferences.
- **Requirements:** R-01, Q-05, Q-06
- **Decisions:** ADR 0168
- **Implementation:** Hub for cross-cutting admission; independent testing and review.
- **PR:** pending joined verification.

## Goal
Host a bounded session and join in one action over LAN or a configured remote route.

## Scope
Three access modes, host limit 2–8, one-time hashed private code, generated public passcode, verified WebRTC offer/answer in the background, optional direct and HTTPS rendezvous, admission and role lifecycle. Public modes depend on 0737 passing the data boundary gate.

## Likely files
Hub owns existing editor collaboration, transport, peer and wire integration. New admission, signaling and rendezvous modules belong to this round. Hub reserves `tests/test_main.cpp` and build scripts.

## Acceptance criteria
1. Default four, lower without dropping peers, atomic limit and lease release on timeout or failure, eight participants through joined changes.
2. Successful and rejected invites, expiry, revocation, replay, malformed signaling, authenticated protected join, no project bytes before admission, LAN, direct address and forced TURN.
3. Viewer role cannot publish or backfill local edits. Public modes active only with the permission-aware route.

## Tests and checks to run
Run focused collaboration tests through built Windows and Linux executables, joined editor and relevant stress checks, and Windows/Linux/macOS CI on the cumulative head. Use isolated scratch replicas and coordinate build leases through the Hub.

## Risks and edge cases
Account for disconnects, restart and queued edits, conflicting offline changes, stale capabilities and dependency-free builds. Verify native long paths for the separate filtered-view store without changing Windows settings. Preserve local drafts. Record physical-network checks separately from loopback proof.

## Documentation to update
Update the collaboration guide and `changelog.d/0736-collab-host.md` with required shared-doc fragment sections. Add a Learn walkthrough where user-facing controls are introduced.

## Outcome
The isolated Windows Invite Only checkpoint (local commit 340db31f) passed 821 collaboration checks. The group covered seven concurrent guests, changing the seat cap without disconnecting connected guests, proof enforcement before synchronization, and durable notes via the actual editor menu. Independent review approved the deferred submenu capture fix. The portable checkpoint archive passed ZIP integrity and dependency checks, with SHA-256 `13a020c7a34779bc1a71df292ee14f13e07158d3740b01a18d73398f6c29c4b1`. This was a scratch test build.

The reference rendezvous service passed its eight integration checks with native Windows WinHTTP and Linux curl adapters. The service rejects redirects and untrusted certificates. A later joined Windows candidate passed 1,692 collaboration checks and 4,483 editor checks, including signed device identity, passcode admission, filtered transforms, reconnect and restoration of the original copy. Its portable test ZIP has SHA-256 b2252e55b81d0183cc479ecb670d1a8f9f17f82956b25e72720a8dc1ad4a66e0. The joined Linux HTTPS fixture ran 1,704 collaboration checks, including a real application public join over the reference service, and had no failures. The host succession actor, hosted platform chain and physical-network checks remain separate acceptance gates.

References [Collaboration guide](../guides/collaboration.md), [Rendezvous service](../guides/collaboration-rendezvous.md), [Editor worker tests](../../tests/test_collab_worker.cpp) and [Capacity tests](../../tests/test_collab_host_capacity.cpp).

The reviewed joined source passed 3,097 collaboration checks on each platform, 4,481 editor checks on Windows, and 4,469 editor checks on WSL Linux. Both production app binaries produced scratch headless screenshots and exited successfully. The Linux HTTPS service rerun exercised the native editor and reported 3,109 collaboration checks with no failures. Two service cases that require the separate native adapter were skipped in that run and covered by the focused adapter suite. The Windows portable test archive passed its dependency and ZIP checks. SHA-256 `5c3686456db16279e3912df997e313a5091982f90829c26585487ab640ed4973`.

The dependency-free Windows run initially found that the Host Succession test hovered the previous popup position while opening a local copy inserted a status row. The corrected fixture follows the current row and tests the same three visible controls. The rerun passed 2,476 collaboration checks and 4,467 editor checks. The native RTC suites passed the corrected fixture on both platforms. The dependency-free editor quick stress completed. Its 1,500-frame input-fuzz section reported no crashes or stale pictures.

Draft PR 537 exposed a peer teardown lifetime error under AddressSanitizer. Going offline passes a key borrowed from the peer table to its removal routine. The routine now compares the host ID and releases the peer's leases before erasing the table entry. The existing majority-receipt test exercises the offline path. The macOS run also missed the permission reconnect fixture's ten-second deadline. That fixture now allows the product's one-minute join deadline plus time to observe the new head and reports both workers' state if it fails. It still requires a new nonempty filtered head, a connected peer, the permitted object, denied edits after the rule change and restoration of the local copy.

The focused AddressSanitizer and UndefinedBehaviorSanitizer suite passed 154 peer checks. Both joined collaboration suites passed 3,097 checks after the lifetime fix. The Windows and WSL Linux editor groups passed 4,482 and 4,469 checks respectively. The updated Windows ZIP passed its integrity and dependency checks, SHA-256 `d1fac82bf855db16d27e536ed554a3006f254131a9fdbe6757a36e7b9d38b7e9`.
