# 1076: Incremental bake transfer

- **Status:** in review
- **Authorization:** Owner-approved 1.2.5 plan, Hub brief 1076 on 439a18a3
- **Requirements:** R-05 and R-11 linear baked lighting, R-06 bridge interchange, R-10 exclude camera filters, Q-03 tests, Q-04 and Q-06 worker preparation, Q-05 read-only snapshots
- **Decisions:** ADR 0183 and 0140
- **Implementation:** assigned sender worker
- **PR:** Hub integration pending

## Goal
Send only changed baked atlas content and assignments to each eligible peer.

## Scope
- In: adapt completed LightingData to 1065, compare full eligible snapshots per session, emit pages, bindings and clears with monotonic generations.
- In: prepare independent legacy Unity page and UV keys on completed bakes, including direct versus mixed membership. Retain serial fallback for unprepared pages.
- Out: Unity wire changes, dispatcher wiring, transport and scheduling (1071/1074), mesh checks (1075), receiver asset ownership and display.

## Likely files
- src/editor/ll125/ll125_pages.h and .cpp
- src/render/lightmapper.h and .cpp
- tests/ll125/test_1076.cpp

## Acceptance criteria
1. Shared pages go once, identical rebakes send zero page bytes, an isolated edit sends only its page and necessary bindings. Binding-only edits send no page.
2. Include direction and mask only when supported and available. Reject malformed requested planes and invalid references without committing.
3. Clear supersedes pending assignments. Reject late completion, retry cancelled transfers, and resend on fresh session.

## Tests and checks to run
- Unit: ll125 1076 and editor on Windows and Linux through Hub, CI full suite.
- Stress: joined interrupted stream and dirty mansion bake via Hub. No geometry changes.

## Risks and edge cases
- Keep state per peer, scene and session. Guard against dropped in-flight data, old completions and invalid source pages. Only complete snapshots may imply deletion.

## Documentation to update
- changelog.d/1076-incremental-bake-transfer.md including architecture.

## Outcome
Independent test engineer added five cases in tests/ll125/test_1076.cpp. Review found missing fourth mask data could silently encode full visibility for an assigned light. Added rejection and a regression.

On base 439a18a3 with the 1065 sample, a Python struct.pack reference check reproduced the 72-byte BAP1 hash 0x0f75d26558ca5ea1. Comparing snapshots for owners 7, 8 and 9 gave 72, 0, 72, 0 and 0 page bytes for initial, identical, edited, placement-only and cleared states. This checks fixture expectations only. Fragment audit and whitespace checks passed.

Hub to join 1065 and 1071–1075 and run ll125_1076, editor, lighting and Live Link suites. Confirm 1071 consumes link_page and link_uv in the Unity legacy path. Negotiated delivery requires transactional receiver confirmation and stale generation rejection. The one-way 1074 transport alone cannot prove those guarantees. Reopened RGB direction maps lack the divisor and omit that plane. Engine, GPU and CI evidence pending.

## Joined integration on 48a814e1
Hub approved j1076 for the submission adapter, pages and tests. Add src/editor/ll125/ll125_bake_adapter.cpp and .h. j1071 owns live callsites and receipts, j1083 owns UI. Use the checked source snapshot, exact evaluated corners and packed UV2, route validation, page delta and bounded staged transport. Preserve legacy peers. Reject stale geometry, missing capability, unavailable data, unsupported channels and queue failure without changing confirmed state. Test accepted, rejected, retry, clear and stale receipt paths. Native and engine runs require Hub slots.

The explicit per-peer submission validates Contribute GI, active static renderers, matching mesh placement, route and negotiated planes. It checks custom UV2 across all owners sharing a page with prepare_charts and queues one generation through TransferQueue. Include evaluated source vertex, loop, local position and packed UV2 for new or changed geometry. Preserve confirmed geometry on page-only edits. Only an applied receipt for the pending generation advances the baseline. Removing the source can supersede a pending submission with a clear.

Independent tests added a Scene mesh and queue fixture in tests/ll125/test_1076.cpp. Review identified that the initial envelope omitted the actual UV2 mapping. The updated case checks the corner bytes and page-only omission. A Python reference using struct.pack for BAP1, BAB1 and three 28-byte corners produced a 503-byte envelope and verified reassembly and truncation checks. This fixture and source-callsite inspection do not execute the native adapter. Joined UI atlas_control, Sessions::submit_bake, Sessions::update and receipt dispatch require a Hub build. No receiver application or performance claim. Limitations include synchronous explicit submission, 300000 corners total and a 64 MiB source-page budget before the queue applies its own complete-frame limit.
