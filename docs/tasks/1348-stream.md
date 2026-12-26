# 1348: Verify identical Live Link edits on two clients

- **Status:** in review
- **Authorization:** Hub assignment for the owner-approved 1.2.5 release blocker
- **Requirements:** R-06, Q-03
- **Decisions:** ADR 0055
- **Implementation:** stream1348 worker from 52a191a9a
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)

## Goal
Make the two-client assertion at tests/test_livelink.cpp:575 reliable when sender threads run at different speeds. Linux 7feddffca reported unequal streams in linux7fed/recovery/test.log at line 3343.

## Scope
Correct the loopback fixture for independent per-client coalescing. Keep production queue policy, transport, editor and bridge behavior unchanged.

## Likely files
tests/test_livelink.cpp, the two-client case.

## Acceptance criteria
1. Confirm initial sync on both peers. Send five distinct material and position edits, verifying both clients receive each ordered pair with the expected values before the next edit.
2. Preserve nonempty raw stream equality, detect extra or missing messages, and keep all disconnect, survivor and reconnect assertions.
3. No production changes, sleeps to pace edits, relaxed comparisons or retries of failed tests.

## Tests and checks to run
Focused CPU checks, independent testing then review, fragment and whitespace checks. Linux QA should repeat the two-client filter on a fresh binary. Hub owns joined livelink and editor groups on Windows and Linux and full CI. No geometry or performance changes requiring stress.

## Risks and edge cases
A queued keyed update can be replaced on one client after another has sent it. An unchanged initial position may emit no transform. Material edits must invalidate cached state.

## Documentation to update
changelog.d/1348-stream.md only. No user-facing change.

## Outcome
Link::Impl::compare_object in src/editor/livelink.cpp queues a keyed material before a keyed transform. Server::Impl::enqueue_locked in src/core/net_server.cpp can replace either independently for each peer. The failed Linux log lacks per-peer payloads, so the exact schedule is unknown.

A Windows CPU probe using net::Server::send_batch and two LineClients reproduced unequal streams in 78 of 100 synthetic bursts. All 100 runs reading each pair before the next edit matched without replacement. Probe source and command are in the Hub sample stream1348.md. Clang C++17 syntax and fragment checks passed. Fresh editor-backed and joined verification remain with Linux QA and Hub.

Independent testing confirmed the unchanged disconnect path and rejected 39 negative sequence variants in a separate model. Independent source review approved the test change. Neither check ran the editor-backed binary.
