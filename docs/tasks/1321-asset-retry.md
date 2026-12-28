# 1321: Bound Live Link asset retries after refusal

- **Status:** in review
- **Authorization:** Hub assignment for the owner-authorized 1.2.5 release blocker on 727fe12ad.
- **Requirements:** R-06, task 1073 asset delivery and task 1064 receipt identity.
- **Decisions:** ADR 0055 and 0178 remain unchanged. Retry state stays local to each peer.
- **Implementation:** Sender adapter worker with independent test and review roles.
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555) via Hub

## Goal
Stop resending unchanged static assets after repeated refusal. The Hub bake1131-live r5, r7 and r8 runs reported hundreds of rejections per run.

## Scope
- In scope are per-owner retry limits, dependency handling and recovery.
- Geometry parity belongs to 1322. Receiver changes, wire changes and new controls are outside this round.

## Likely files
- src/editor/ll125/ll125_asset_adapter.cpp for scheduling and receipts.
- tests/ll125/test_1073.cpp for CPU adapter tests.

## Acceptance criteria
1. Allow one automatic retry with a fresh revision. After two rejections, repeated ticks send no further unchanged request for that owner, including removals.
2. Preserve acknowledged bindings and dependency ordering. Independent objects still progress even if the refused source changes between receipts and stale receipts cannot release a refusal.
3. Corrected source geometry, explicit preset reapplication via configure and a fresh connection each allow delivery again. Each new attempt sequence remains bounded. Global texture refreshes alone cannot reset it.

## Tests and checks to run
Exercise real adapter queue and receipt fixtures offline. Check whitespace and fragment format. Hub runs joined ll125_1073 and editor groups on Windows and Linux, CI and the Unity bake reproductions. No geometry algorithm or stress change.

## Risks and edge cases
Reconciliation rebuilds the catalog after partial failure. Preserve refusal identity separately, handle edits between receipts and avoid retiring parents needed by rejected children.

## Documentation to update
Include the round 1321 changelog fragment under ADR 0123.

## Outcome
The independent test engineer extended the shared static props fixture in tests/ll125/test_1073.cpp. The Windows scratch runner called run_ll125_1073_tests with the changed adapter and fixture against 727fe12ad lite objects. The first run passed 10,477 checks (build/1321/initial.log). Independent review identified starvation during repeated edits and a retry reset from unrelated texture refreshes. The revised fixture checks both. A separate cursor limit ensures fairness within each plan. The revised Windows runner passed all 10 tests with 10,466 checks and zero failures (build/1321/check.log). The changelog check passed for 180 fragments. Fresh independent review approved tree 3ea6ae64886595abbc1761df944e60592e1a33f6 after both fixes. Joined Hub verification remains pending.

AssetAdapter::ack retains the last accepted binding. State::send compares the sampled source before capture, so an edit during delivery gets its own retry. Sessions::preset calls configure to explicitly retry. Receiver-only or image-only corrections require preset reapplication or reconnect if owner fields stay unchanged. The image generation is global and still invalidates regular catalog observations. Local catalog reconciliation can still revisit suppressed owners.
