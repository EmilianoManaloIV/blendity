# 1077: Bake routing and job control

- **Status:** in review
- **Authorization:** Owner approved 1.2.5 plan, Hub assignment 1077
- **Requirements:** R-05 and R-11 lighting, Q-03 through Q-06 tests and responsiveness. Preserve file IO (R-06), filters (R-10) and undo (Q-05) by making no scene edits.
- **Decisions:** ADR 0183, 0106, 0123, 0134
- **Implementation:** sender policy and job controller
- **PR:** Hub integration pending

## Goal
Explain the safest available lighting route and keep the last usable bake until a staged replacement succeeds.

## Scope
- In scope are per-target decisions and job lifecycle over normalized protocol and atlas facts.
- Receiver execution, transport, persistent assets, scheduling and UI belong to consumers. No new wire format.

## Likely files
- src/editor/ll125/ll125_routing.h and .cpp
- tests/ll125/test_1077.cpp

## Acceptance criteria
1. Automatic protects destination data, prefers compatible current pages, then recommends eligible native work, then live lights. Explicit Blendity bake, destination bake and lights only respect conflicts and capabilities. Every route and refusal explains the action.
2. Reject stale or incompatible pages, direct light duplication, origin echo and unsupported channels. Preserve legacy paths.
3. Planning never starts work. Require explicit authorization or a debounced project opt-in for dirty native work. Expose estimates, monotonic progress, validation and commit.
4. Cancellation, timeout, disconnect, failed validation and obsolete callbacks cannot replace the previous result. Mark stale and hide invalid assignments independently.

## Tests and checks to run
- Group ll125_1077 with route matrix and interrupted replacement followed by retry. Hub runs joined Editor, Live Link and responsiveness checks on reserved machines.

## Risks and edge cases
Identity reuse across reconnects, changed inputs in flight, absent capabilities and native conflicts. Scope each controller to one target and use fresh job IDs. Copies are read-only inspector snapshots. Moves transfer worker control.

## Documentation to update
changelog.d/1077-bake-routing-and-job-control.md

## Outcome
Independent test engineer supplied eight cases in ll125_1077. A script translation exercised 16,384 route combinations and interruption/retry paths. Native compilation, receiver integration, responsiveness, review disposition and CI remain tracked by the Hub return for 1077.

## Joined regression on eb26d9655

- **Status:** approved follow-up by Hub for the failure at tests/test_livelink.cpp:682 in joined-hci.log.
- Restore legacy Unity lightmaps delivery through src/editor/livelink.cpp and retain all existing assertions in tests/test_livelink.cpp. Check initial bake, changed HDR pixels, delayed capability hello, invalidation and legacy isolation against ADR 0183. A capable peer must receive matching page and binding identifiers on the UV2 mesh without depending on unrelated work.
- Reproduce with isolated Linux snapshot 48a814e1 and BLENDITY_TEST_FILTER="livelink: completed HDR bakes". Inspect replay records, add regression coverage and request joined recompilation and rerun from Hub.

### Joined outcome
The isolated 48a814e1 Linux binary failed 1 of 74 checks. The replay shows matching binding 4 and mesh for the moved object, but no page. Its pixels matched the prior bake exactly. Tracking source page presence retained recipients after the last valid placement disappeared.

Link::Impl::lightmaps now tracks valid references for the whole snapshot and retires the page after the final unbind. The original 0836 test remains intact. A second test covers two owners sharing a page, movement of one then both, restoration and clear. Hub rerun required on the compiled joined head. See the j1077 return for replay paths and independent review.
